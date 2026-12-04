// Included by appearance_contract_tests.cpp. Compare the incremental editor
// packet with ordinary complete publication in the same camera and GL context.
void editing_sketch_layer(QApplication& application) {
    viewer::MeshView view;view.resize(640,480);view.show();
    auto top=view.camera_state();top[0]=1;top[1]=top[2]=top[3]=0;view.set_camera_state(top);
    kernel::ViewerMesh base;
    base.vertices={{-60,-40,-3},{60,-40,-3},{60,40,-3},{-60,40,-3}};
    base.triangles={0,1,2,0,2,3};base.triangle_references={{"body","face",{}},{"body","face",{}}};
    base.original_references.vertices=base.vertices;base.original_references.triangles=base.triangles;
    base.original_references.triangle_references=base.triangle_references;
    view.set_mesh(base);application.processEvents();
    const auto camera=view.camera_state();
    const std::vector<viewer::CandidateKind> general_kinds{viewer::CandidateKind::Container,viewer::CandidateKind::Face,
        viewer::CandidateKind::Edge,viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,
        viewer::CandidateKind::SketchPoint,viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,
        viewer::CandidateKind::SketchAxis,viewer::CandidateKind::Dimension,viewer::CandidateKind::SketchConstraint,
        viewer::CandidateKind::Symbol,viewer::CandidateKind::TemplateImage,viewer::CandidateKind::TemplateRegion,
        viewer::CandidateKind::SketchExternalReference};
    const std::vector<viewer::CandidateKind> sketch_kinds{viewer::CandidateKind::SketchPoint,viewer::CandidateKind::SketchSegment,
        viewer::CandidateKind::SketchCurve,viewer::CandidateKind::SketchAxis,viewer::CandidateKind::Dimension,
        viewer::CandidateKind::SketchConstraint,viewer::CandidateKind::SketchExternalReference,
        viewer::CandidateKind::Symbol,viewer::CandidateKind::TemplateImage,viewer::CandidateKind::TemplateRegion};
    view.set_selection_contract(general_kinds);
    auto sketch=sketcher::Sketch::create_default();
    const auto line=sketch.add_segment(-25,-15,25,-15);
    const auto circle=sketch.add_circle(0,10,9);
    static_cast<void>(sketch.add_arc(-30,20,-30,25,-25,20));
    auto length=sketch.create_segment_dimension(line);sketch.apply_dimension(length);
    auto radius=sketch.create_circle_radius_dimension(circle);sketch.apply_dimension(radius);
    view.set_active_sketch_owner(sketch.id);view.set_geometry_editing_presentation(true);
    const auto render=[&]{application.processEvents();view.clear_selection();view.repaint();return view.grabFramebuffer();};
    const auto candidates=[&] {
        std::vector<std::vector<viewer::ViewerCandidate>> hits;
        for(int y=40;y<view.height();y+=40)for(int x=40;x<view.width();x+=40)
            hits.push_back(view.selection_candidates_at(QPointF(x,y)));
        return hits;
    };
    std::size_t cases{};
    for(bool passive_annotation:{false,true})for(bool reopened:{false,true})for(bool locked:{false,true})for(bool driving:{false,true})
        for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::Shaded,viewer::DisplayMode::ShadedWithEdges}) {
        base.edges.clear();base.original_references.edges.clear();
        if(passive_annotation) {
            auto edge=sketch.viewer_mesh().edges.front();edge.reference.owner_id="passive-symbol";edge.reference.semantic_key="symbol:passive";
            base.edges.push_back(edge);base.original_references.edges.push_back(edge);
        }
        auto current=reopened?sketcher::Sketch::from_serialized(sketch.serialized()):sketch;
        for(int edit=0;edit<3;++edit) {
            require(current.set_dimension_value(radius.id,9.+edit),"Sketch radius edit failed");
            require(std::abs(current.circles.front().radius-(9.+edit))<1e-8,"Sketch radius equation changed");
            auto packet=current.viewer_mesh();
            for(const auto* semantic:{"symbol:test","repeat_region:test","template_image:test"}) {
                auto edge=packet.edges.front();edge.reference.semantic_key=semantic;
                packet.edges.push_back(std::move(edge));
            }
            for(auto& dimension:packet.dimensions){dimension.driving=driving;dimension.locked=locked;}
            view.set_display_mode(mode);view.set_mesh(base,false);view.set_camera_state(camera);
            const auto background=render();const auto publication=view.base_mesh_revision();
            const auto references=view.reference_mesh_build_count();
            require(view.set_editing_sketch_mesh(sketch.id,packet),"Native Sketch layer rejected");
            require(view.base_mesh_revision()==publication&&view.reference_mesh_build_count()==references,
                "Sketch layer rebuilt the solid/reference publication");
            const auto layered=render();
            view.set_selection_contract(sketch_kinds);
            const auto local_hits=candidates();view.set_selection_contract(general_kinds);const auto all_hits=candidates();
            auto filtered=all_hits;
            for(auto& hits:filtered)std::erase_if(hits,[&](const auto& hit) {
                return std::ranges::find(sketch_kinds,hit.kind)==sketch_kinds.end();
            });
            require(filtered==local_hits,"Small Sketch picker differs from full scene picker");
            // Replacement, removal and invalid packet rejection are independent
            // of a later full set_mesh; they must restore the exact base packet.
            auto invalid=packet;invalid.vertices.push_back({1,2,3});
            require(!view.set_editing_sketch_mesh(sketch.id,std::move(invalid)),"Solid accepted as Sketch layer");
            require(render()==layered,"Rejected layer changed the scene");
            require(view.set_editing_sketch_mesh(sketch.id,packet),"Repeated Sketch layer failed");
            require(render()==layered,"Repeated Sketch layer changed presentation");
            view.clear_editing_sketch_mesh();require(render()==background,"Removing Sketch layer changed its base");
            auto full=base;
            full.edges.insert(full.edges.end(),packet.edges.begin(),packet.edges.end());
            full.points=packet.points;full.axes=packet.axes;full.dimensions=packet.dimensions;
            full.constraint_markers=packet.constraint_markers;full.images=packet.images;
            view.set_mesh(std::move(full),false);view.set_camera_state(camera);
            require(render()==layered,"Sketch layer differs from full publication");
            view.set_selection_contract(sketch_kinds);
            require(candidates()==local_hits,"Sketch layer changed local picking identities/order");
            view.set_selection_contract(general_kinds);require(candidates()==all_hits,"Sketch layer changed general picking identities/order");
            ++cases;
        }
    }
    view.set_mesh(base,false);require(view.set_editing_sketch_mesh(sketch.id,sketch.viewer_mesh()),"Invalidation fixture layer missing");
    auto replacement=base;for(auto& point:replacement.vertices)point.z-=1;
    view.set_mesh(replacement,false);const auto replaced=render();const auto publication=view.base_mesh_revision();
    view.clear_editing_sketch_mesh();require(view.base_mesh_revision()==publication&&render()==replaced,"Retired layer restored stale source geometry");
    std::cout<<"Editing Sketch layer: "<<cases<<" repeated radius edits, persisted round trips, display states, exact framebuffers and picking orders passed\n";
}
