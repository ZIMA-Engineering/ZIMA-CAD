// Included inside the Assembly command verification after activating a real
// source Part. Draft fixture geometry is never committed or saved.
const auto source_id=window.workspace_.active_document_id();
const auto occurrence=window.workspace_.active_occurrence_path();
check(window.workspace_.open_part(source_id)&&!occurrence.empty(),
    "Progressive previews require an active Part occurrence");
const auto initial_revision=window.workspace_.open_part(source_id)->session.revision();
const auto settle=[&] {
    QElapsedTimer elapsed;elapsed.start();
    const auto running=[&] {
        const auto animations=view->findChildren<QVariantAnimation*>();
        return std::ranges::any_of(animations,[](const auto* a){return a->state()==QAbstractAnimation::Running;});
    };
    while(running()&&elapsed.elapsed()<5000) {
        QEventLoop loop;QTimer::singleShot(16,&loop,&QEventLoop::quit);loop.exec();
    }
    check(!running(),"Progressive preview camera did not settle");flush();render_frame();
};
const auto unchanged=[&] {
    check(window.workspace_.open_part(source_id)->session.revision()==initial_revision&&
        window.execute_console_command("documents").data==before,
        "Intermediate preview committed its pending definition");
    check(view->mesh().vertices==material_vertices&&view->mesh().triangles==material_triangles&&
        view->mesh().triangle_references==material_faces,
        "Intermediate preview changed surrounding Assembly material or identity");
    check(kernel::body_calculation_count.load()==command_calculations,
        "Intermediate preview calculated material");
};
const auto same_point=[](kernel::Vec3 a,kernel::Vec3 b) {
    return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-8;
};
const auto verify_wire=[&](SweepPlacementDialog* parent,int completed,bool loft,bool planar) {
    std::vector<kernel::ViewerEdge> expected;
    if(loft)expected=document::loft_definition_mesh(window.workspace_.open_part(source_id)->session.document(),parent->pending,window.primitive_reference_geometry_).edges;
    else expected=planar?document::PartDocument::sweep2d_sketch_edges(parent->pending):
        document::PartDocument::helical_sketch_edges(parent->pending);
    check(!expected.empty(),"Completed Sketch has no exact authored preview source");
    kernel::ViewerMesh transformed;transformed.edges=expected;
    const auto& part=window.workspace_.open_part(source_id)->session.document();
    transformed=part.place_body_mesh(std::move(transformed),part.body_history.active_body_id());
    const auto path=assembly::InstancePath::decode(occurrence);
    std::vector<kernel::Vec3> points;
    for(auto& edge:transformed.edges) {
        for(auto& point:edge.points)point=window.workspace_.occurrence_point_to_scene(window.workspace_.displayed_document_id(),path,point);
        const auto found=std::ranges::find_if(view->transient_edges(),[&](const auto& candidate) {
            return candidate.reference.owner_id==edge.reference.owner_id&&
                candidate.reference.semantic_key==edge.reference.semantic_key&&candidate.reference.instance_path==occurrence;
        });
        check(found!=view->transient_edges().end()&&found->points.size()==edge.points.size(),
            "Completed Sketch disappeared from its parent's intermediate preview");
        for(std::size_t i=0;i<edge.points.size();++i) {
            check(same_point(found->points[i],edge.points[i]),"Intermediate preview has the wrong Body/occurrence frame");
            points.push_back(edge.points[i]);
        }
    }
    // Fitting is inspection setup, outside measured command/return latency.
    view->set_projection_mode(viewer::ProjectionMode::Orthographic);view->fit_points(points);flush();
    for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
        view->set_display_mode(mode);flush();render_frame();
        const auto frame=view->grabFramebuffer();
        std::size_t visible{};
        for(const auto& edge:transformed.edges)for(std::size_t i=1;i<edge.points.size();++i) {
            const auto a=edge.points[i-1],b=edge.points[i];
            const auto origin=view->ray_at(QPointF(0,0)),right=view->ray_at(QPointF(1,0)),down=view->ray_at(QPointF(0,1));
            check(origin&&right&&down,"Intermediate preview has no orthographic rays");
            const auto dx=kernel::dimension_sub(right->first,origin->first),dy=kernel::dimension_sub(down->first,origin->first);
            const auto delta=kernel::dimension_sub(kernel::Vec3{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5},origin->first);
            const QPointF pixel(kernel::dimension_dot(delta,dx)/kernel::dimension_dot(dx,dx),kernel::dimension_dot(delta,dy)/kernel::dimension_dot(dy,dy));
            if(!view->rect().contains(pixel.toPoint()))continue;
            const QPoint center(qRound(pixel.x()*view->devicePixelRatioF()),qRound(pixel.y()*view->devicePixelRatioF()));
            bool cyan=false;
            for(int y=-3;y<=3;++y)for(int x=-3;x<=3;++x)if(frame.rect().contains(center+QPoint(x,y))) {
                const auto color=frame.pixelColor(center+QPoint(x,y));
                cyan=cyan||(color.red()<90&&color.green()>120&&color.blue()>150);
            }
            visible+=cyan;
        }
        check(visible>0,"Intermediate authored wire is present in data but invisible in the rendered View");
    }
    std::cout<<"Progressive preview stage="<<completed<<" exact_edges="<<transformed.edges.size()
        <<" rendered_modes=3 occurrence="<<occurrence<<std::endl;
};
for(const auto* command:{"sweep2dAction","helicalCurveAction","helicalSweepAction","loftAction"}) {
    const auto selected=qEnvironmentVariable("ZIMA_VERIFY_PROGRESSIVE_COMMAND");
    if(!selected.isEmpty()&&selected!=QString::fromLatin1(command))continue;
    const bool planar=std::string_view(command)=="sweep2dAction";
    const bool loft=std::string_view(command)=="loftAction";
    const int stages=std::string_view(command)=="helicalSweepAction"?3:2;
    auto* action=window.findChild<QAction*>(command);check(action&&action->isEnabled(),"Progressive command is unavailable");
    std::cout<<"Progressive preview command="<<command<<std::endl;
    measure("progressive-open",[&]{action->trigger();});
    auto* parent=dynamic_cast<SweepPlacementDialog*>(window.properties_dialog_);
    check(parent&&parent->isVisible(),"Progressive command Properties did not open");
    for(int stage=0;stage<stages;++stage) {
        PrimitivePropertiesDialog* child{};
        const auto enter=[&] {
            if(loft) {
                auto* editor=dynamic_cast<LoftDialog*>(parent);check(editor,"Loft editor missing");
                editor->open_sketch(false,stage);flush();
                child=dynamic_cast<PrimitivePropertiesDialog*>(window.properties_dialog_);
                check(child&&child->isVisible(),"Loft profile Properties missing");
                if(stage)check(child->set_inline_parameter_value("profile_offset",20.),"Loft profile plane offset unavailable");
                auto* button=child->findChild<QPushButton*>("featureSketchButton");check(button&&button->isEnabled(),"Loft Sketch button unavailable");button->click();
            } else {
                // The profile table invokes this same command-owned callback.
                if(stage==0) {
                    auto* button=parent->findChild<QPushButton*>(planar?"sweep2dSketch0":"helicalSketch0");
                    check(button&&button->isEnabled(),"First Sketch button unavailable");button->click();
                }else parent->edit_sketch(stage);
            }
        };
        measure("progressive-sketch-enter",enter);settle();
        check(window.active_sketch_for_test(),"Progressive command did not enter its owned Sketch");
        if(loft) {
            check(window.helical_sketch_context_.has_value(),"Loft lost its exact owned reference context");
            const auto& part=window.workspace_.open_part(source_id)->session.document();
            auto context=part.place_body_mesh(*window.helical_sketch_context_,part.body_history.active_body_id());
            const auto path=assembly::InstancePath::decode(occurrence);
            const auto point=[&](auto p){return window.workspace_.occurrence_point_to_scene(window.workspace_.displayed_document_id(),path,p);};
            const auto& actual=view->mesh().original_references;
            const auto identity=[&](const auto& a,const auto& b){return a.owner_id==b.owner_id&&
                a.semantic_key==b.semantic_key&&a.instance_path==occurrence;};
            for(const auto& expected:context.original_references.points) {
                const auto found=std::ranges::find_if(actual.points,[&](const auto& p){return identity(p.reference,expected.reference);});
                check(found!=actual.points.end()&&same_point(found->position,point(expected.position)),
                    "Loft owned reference point changed its exact occurrence frame");
            }
            for(const auto& expected:context.original_references.edges) {
                const auto found=std::ranges::find_if(actual.edges,[&](const auto& e){return identity(e.reference,expected.reference);});
                check(found!=actual.edges.end()&&found->points.size()==expected.points.size(),
                    "Loft owned reference curve lost its identity");
                for(std::size_t i=0;i<expected.points.size();++i)
                    check(same_point(found->points[i],point(expected.points[i])),"Loft owned reference curve changed its frame");
                check(found->exact_spline.has_value()==expected.exact_spline.has_value(),"Loft lost an analytical reference spline");
                if(expected.exact_spline) {
                    const auto& a=*found->exact_spline;const auto& b=*expected.exact_spline;
                    check(a.degree==b.degree&&a.knots==b.knots&&a.weights==b.weights&&a.poles.size()==b.poles.size(),
                        "Loft changed its analytical reference spline definition");
                    for(std::size_t i=0;i<b.poles.size();++i)
                        check(same_point(a.poles[i],point(b.poles[i])),"Loft reference spline pole changed its frame");
                }
            }
        }
        check(window.mutate_active_sketch([&](auto& sketch) {
            if(planar&&stage==0)static_cast<void>(sketch.add_segment(0,0,60,30));
            else if(!loft&&!planar&&stage==1)static_cast<void>(sketch.add_segment(0,0,-1,30));
            else {
                const double radius=loft?10.:stage==0?20.:2.;
                static_cast<void>(sketch.add_circle(0,0,radius));
                if(!loft&&!planar&&stage==0)static_cast<void>(sketch.add_point(radius,0));
            }
        }),"Cannot author intermediate Sketch fixture");
        window.preserve_view_on_refresh_=true;window.refresh_scene();flush();render_frame();
        auto* finish=window.findChild<QAction*>("finishSketchAction");check(finish&&finish->isEnabled(),"Sketch Finish unavailable");
        measure("progressive-sketch-finish",[&]{finish->trigger();});
        check(!window.active_sketch_for_test(),"Finish left an owned Sketch active");
        if(loft) {
            check(child&&child->isVisible(),"Loft Sketch did not return to owned Properties");
            measure("progressive-profile-accept",[&]{child->buttons()->button(QDialogButtonBox::Ok)->click();});
        }
        check(parent->isVisible(),"Completed Sketch did not restore its parent Properties");
        verify_wire(parent,stage,loft,planar);unchanged();
        // Reopening then cancelling a Sketch must retain the preceding stages.
        measure("progressive-sketch-reopen",enter);settle();
        measure("progressive-sketch-cancel",[&]{window.findChild<QAction*>("cancelSketchAction")->trigger();});
        if(loft)measure("progressive-profile-cancel",[&]{child->buttons()->button(QDialogButtonBox::Cancel)->click();});
        verify_wire(parent,stage,loft,planar);unchanged();
    }
    view->set_camera_state(camera);flush();
    measure("progressive-cancel",[&]{parent->reject();});unchanged();
}
std::cout<<"Progressive Assembly previews: selected commands retained exact drafts, rendered intermediate wires and Cancel; no OCCT calculation\n";
return 0;
