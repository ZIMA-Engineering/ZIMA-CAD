static void verify_pattern_exclusion_contexts(QApplication& application,const std::filesystem::path& directory,bool planar_path=false) {
    using namespace zima;
    const auto check=[](bool value,const char* text){if(!value)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    for(const std::string context:{"whole-body","nested-part","assembly","nested-assembly","fillet"}) {
        kernel::OcctKernel engine;
        auto part=document::PartDocument::create_default();
        auto stock=test::rectangular_feature(part,{8,6,4});
        for(auto& point:part.sketches.back().points)point.x+=20;
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Source Body");
        graph.insert({document::PartHistoryKind::Feature,stock.id});part.history={stock};part.set_body_history(graph);
        auto calculated=engine.evaluate_history(part.kernel_operations());
        std::string source_id=stock.id;
        if(context=="fillet") {
            const auto edge=std::ranges::find_if(calculated.back().mesh.edges,[](const auto& value) {
                return value.reference.valid()&&value.points.size()==2&&
                    std::abs(value.points.front().z-value.points.back().z)>3.9;
            });
            check(edge!=calculated.back().mesh.edges.end(),"Fillet grip fixture edge missing");
            auto fillet=document::PartDocument::create_fillet_container({edge->reference});
            fillet.edge_treatment.primary_size=.5;source_id=fillet.id;
            part.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);part.history.push_back(fillet);
            calculated=engine.evaluate_history(part.kernel_operations());
        }
        const auto part_file=directory/(context+"-source.prtz");part.save(part_file,calculated);
        const bool assembly_context=context=="assembly"||context=="nested-assembly";
        const bool nested=context=="nested-part"||context=="nested-assembly";
        auto child=assembly::AssemblyDocument::create_default();
        auto component=assembly::AssemblyDocument::create_part_occurrence("Source",part.document_id,part_file,calculated.back());
        child.components={component};
        const auto child_file=directory/(context+"-child.asmz");child.save(child_file);
        auto target_file=assembly_context?child_file:part_file;
        auto displayed_file=target_file;
        const auto target_id=assembly_context?child.document_id:part.document_id;
        if(assembly_context)source_id=component.occurrence_id;
        if(context=="whole-body")source_id=body;
        std::string prefix,passive_path;
        if(nested) {
            auto top=assembly::AssemblyDocument::create_default();
            auto active=assembly_context?
                assembly::AssemblyDocument::create_assembly_occurrence("Active",child.document_id,child_file,child):
                assembly::AssemblyDocument::create_part_occurrence("Active",part.document_id,part_file,calculated.back());
            active.placement.x=35;active.placement.y=-20;active.placement.rotation_z=35;
            auto passive=component;passive.occurrence_id+="-passive";passive.placement.y=60;
            top.components={active,passive};displayed_file=directory/(context+"-top.asmz");top.save(displayed_file);
            prefix=assembly::InstancePath{}.child(active.occurrence_id).encoded();
            passive_path=assembly::InstancePath{}.child(passive.occurrence_id).encoded();
        }
        app::AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));
        // Keep the tested grip outside the longest localized properties form,
        // as in the language matrix above. A covered grip is not mouse input.
        window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(2200,1000);window.show();
        const auto run=[&](const std::string& command,const commands::Json& arguments=commands::Json::object()) {
            auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",arguments}}.dump()));
            if(!result.ok)throw std::runtime_error(command+": "+result.message);flush();return result;
        };
        check(window.open_document_path(QString::fromStdWString(displayed_file.wstring())),"Copy context fixture cannot open");flush();
        if(nested)run("component.activate",{{"instance_path",prefix}});
        if(!assembly_context) {
            if(context=="whole-body")run("body.activate");
            else run("body.activate",{{"body",body}});
        }
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
        check(view,"Copy context View missing");
        const auto has_passive=[&]{return !nested||std::ranges::any_of(view->mesh().triangle_references,
            [&](const auto& ref){return ref.instance_path==passive_path;});};
        window.findChild<QAction*>("patternAction")->trigger();flush();
        const auto find_dialog=[&]{return dynamic_cast<app::DerivedCopyDialog*>(window.findChild<QDialog*>("patternDialog"));};
        auto* dialog=find_dialog();check(dialog,"Copy context Pattern dialog missing");const auto id=dialog->pending.id;
        dialog->request_input(app::DerivedCopyDialog::first_source_field);dialog->set_source(source_id,QStringLiteral("Source"));
        if(planar_path) {
            dialog->findChild<QComboBox*>("patternMode")->setCurrentIndex(2);
            auto path=sketcher::Sketch::create_default();path.owner_container_id=id;path.plane_auto=false;
            static_cast<void>(path.add_circle(0,0,20));dialog->set_sketch(0,path);
            dialog->findChild<QSpinBox*>("patternPathCount")->setValue(3);
        }else {
            dialog->findChild<QSpinBox*>("patternCount0")->setValue(3);
            dialog->findChild<QDoubleSpinBox*>("patternSpacing0")->setValue(18);
        }
        flush();
        view->set_camera_frame({planar_path?-40.:50.,planar_path?0.:20.,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,200,45);
        dialog->move(8,8);flush();auto camera=view->camera_state();
        check(has_passive(),"Copy preview lost passive top-level context");
        const auto excluded=planar_path?"copy-path-1":"copy-x1-y0-z0";
        const auto semantic=std::string("pattern:occurrence:")+excluded;
        std::optional<QPointF> hit;double closest=std::numeric_limits<double>::max();
        for(int y=8;y<view->height()-8;y+=6)for(int x=8;x<view->width()-8;x+=6) {
            if(dialog->geometry().contains(view->mapTo(&window,QPoint(x,y))))continue;
            for(const auto& offer:view->selection_candidates_at(QPointF(x,y)))
                if(offer.owner_id==id&&offer.semantic_key==semantic&&offer.instance_path==prefix&&offer.distance<closest) {
                    hit=QPointF(x,y);closest=offer.distance;
                }
        }
        if(!hit) {
            window.grab().save(QString::fromStdWString((directory/(context+"-grip-missing.png")).wstring()));
            std::cerr<<"Missing context grip="<<context<<" planar="<<planar_path
                <<" input="<<dialog->active_input()<<" path="<<prefix
                <<" view="<<view->width()<<'x'<<view->height()
                <<" dialog="<<dialog->width()<<'x'<<dialog->height()<<std::endl;
        }
        check(hit.has_value(),"Context Pattern grip missing or has the wrong occurrence path");
        const auto mouse=[&](QEvent::Type type,Qt::MouseButton button) {
            QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        const auto toggle=[&] {
            mouse(QEvent::MouseMove,Qt::NoButton);
            for(int i=0;i<30&&(!view->offered_candidate()||view->offered_candidate()->semantic_key!=semantic);++i) {
                mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);
            }
            check(view->offered_candidate()&&view->offered_candidate()->semantic_key==semantic,"Context copy cannot be offered");
            mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
        };
        const auto base=view->base_mesh_revision();
        const auto calls=kernel::body_calculation_count.load();
        const auto state=run("documents").data;camera=view->camera_state();const auto wire=view->transient_edges().size();
        toggle();check(dialog->derived_copy.pattern->excluded_copies.contains(excluded)&&view->transient_edges().size()<wire,
            "Context click did not exclude its own copy");
        check(view->base_mesh_revision()==base&&kernel::body_calculation_count.load()==calls&&view->camera_state()==camera&&run("documents").data==state&&has_passive(),
            "Context copy click changed base geometry, document, camera or passive context");
        if(context=="fillet") {
            toggle();check(dialog->derived_copy.pattern->excluded_copies.empty(),"Fillet copy could not be restored");
            dialog->reject();flush();check(run("documents").data==state,"Fillet copy Cancel changed the source");
        } else {
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!find_dialog(),"Context Pattern OK failed");
            run("save",{{"document",target_id}});
            if(assembly_context) {
                const auto saved=assembly::AssemblyDocument::load(target_file);
                const auto* copy=saved.find_occurrence(id);
                check(copy&&copy->derived_copy->pattern->excluded_copies.contains(excluded)&&copy->nested_snapshot.size()==1,
                    "Assembly copy save lost its exclusion or exact occurrence hierarchy");
                check(std::abs(copy->calculated_source->volume-8*6*4)<1e-7,"Assembly copy contains disabled material");
            } else {
                const auto saved=document::PartDocument::load(target_file);
                const auto* body_copy=saved.body_history.find(id);const auto* feature=saved.find_container(id);
                const auto* parameters=body_copy&&body_copy->derived_copy?&*body_copy->derived_copy:feature?&feature->derived_copy:nullptr;
                check(parameters&&parameters->pattern->excluded_copies.contains(excluded),"Part context native exclusion missing");
                check(std::abs(engine.evaluate_history(saved.kernel_operations()).back().volume-2*8*6*4)<1e-7,
                    "Part context native volume includes an excluded copy");
            }
        }
        std::cout<<context<<": actual grip click, exact occurrence path, passive context, no-work preview and native/Cancel check passed\n";
    }
}
