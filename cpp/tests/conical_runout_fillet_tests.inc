// An authored straight/rotary cutting tool, independent of any user document.
// Its arc floor and sloping sides produce cylinder/plane and torus/cone roots.
void verify_conical_runout_fillet(const kernel::OcctKernel& engine,fs::path directory) {
    for(const double rotation:{0.,37.})for(const bool reverse:{false,true}) {
        auto part=document::PartDocument::create_default();
        document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("Runout fixture"));part.set_body_history(graph);
        const auto append=[&](sketcher::Sketch sketch,document::HistoryContainer feature) {
            sketch.owner_container_id=feature.id;part.sketches.push_back(std::move(sketch));
            part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
            part.history.push_back(std::move(feature));
        };
        auto stock=sketcher::Sketch::create_default();static_cast<void>(stock.add_circle(0,0,30));
        auto cylinder=document::PartDocument::create_feature_container(stock.id);
        cylinder.feature.sides[0].length=200.;append(std::move(stock),cylinder);
        auto sketch=sketcher::Sketch::create_default();
        const double x=4.,y=std::sqrt(26.5*26.5-x*x);
        static_cast<void>(sketch.add_arc(0,0,x,y,-x,y));
        static_cast<void>(sketch.add_segment(x,y,6.,34.));
        static_cast<void>(sketch.add_segment(6.,34.,-6.,34.));
        static_cast<void>(sketch.add_segment(-6.,34.,-x,y));
        const auto axis=sketch.add_segment(-8.,y+15.,8.,y+15.);
        sketch.set_segment_centerline(axis,true);
        auto tool=document::PartDocument::create_feature_container(sketch.id);
        tool.combine_mode=document::CombineMode::Subtract;
        tool.feature.axis_segment_id=axis;
        tool.feature.sides[0].length=50.;
        tool.feature.sides[1].operation=document::FeatureSideOperation::Revolution;
        tool.feature.sides[1].angle_degrees=90.;
        tool.placement.z=100.;
        tool.placement.rotation_x=tool.placement.absolute_rotation_x=180.;
        tool.placement.rotation_z=tool.placement.absolute_rotation_z=rotation;
        append(std::move(sketch),tool);
        const auto cache=workspace::calculate_part_with_resolved_references(engine,part);
        require(!cache.empty()&&cache.back().calculation_errors.empty(),"Conical runout fixture failed");
        document::DocumentSession source(part,cache);
        const auto* input=workspace::calculated_operation_input(source);
        require(input,"Conical runout fixture has no input");
        std::vector<std::vector<kernel::EdgeReference>> routes;
        for(const auto& edge:input->mesh.edges) {
            if(edge.points.size()!=2||std::abs(edge.points.front().z-edge.points.back().z)<49.)continue;
            if(std::abs(std::hypot(edge.points.front().x,edge.points.front().y)-26.5)>1.e-7)continue;
            auto route=kernel::tangent_edge_route(input->mesh.edges,edge.reference);
            require(route.size()==2,"Conical runout lost its line/arc root");
            if(reverse)std::ranges::reverse(route);
            routes.push_back(std::move(route));
        }
        require(routes.size()==2,"Conical runout did not expose both groove roots");
        if(reverse)std::ranges::reverse(routes);
        workspace::Workspace live;live.add_part(part,cache);live.activate(part.document_id);
        auto& session=live.open_part(part.document_id)->session;
        auto fillet=document::PartDocument::create_fillet_container(routes.front());
        fillet.edge_treatment.routes=routes;
        fillet.edge_treatment.route_end_faces.resize(routes.size());
        fillet.edge_treatment.calculation_method=document::EdgeTreatmentParameters::CalculationMethod::Zima;
        std::vector<std::vector<kernel::ViewerEdge>> groups;
        for(std::size_t r=0;r<routes.size();++r)
            groups.push_back(document::current_treatment_selection_wire(fillet.edge_treatment,r,{},input->mesh));
        const auto initial=app::workspace_detail::edge_treatment_preview_wire(
            groups,fillet.edge_treatment,fillet.feature_kind,fillet.id,&input->mesh);
        require(initial.terminal_labels.size()==4,"Conical runout lost terminal identities");
        for(const auto& terminal:initial.terminal_labels) {
            auto& ends=fillet.edge_treatment.route_end_faces.at(terminal.route);
            (terminal.first?ends.first_vertex:ends.last_vertex)=terminal.vertex;
            (terminal.first?ends.first_mode:ends.last_mode)=document::EdgeTreatmentParameters::RouteEndMode::Cut;
        }
        for(const double radius:{.5,1.,2.,1.}) {
            fillet.edge_treatment.primary_size=radius;
            const auto calculations=kernel::body_calculation_count.load();
            const auto wire=app::workspace_detail::edge_treatment_preview_wire(
                groups,fillet.edge_treatment,fillet.feature_kind,fillet.id,&input->mesh);
            require(kernel::body_calculation_count.load()==calculations,"Conical runout preview calculated geometry");
            const auto mode=session.document().find_container(fillet.id)
                ?workspace::EdgeTreatmentEditMode::Replace:workspace::EdgeTreatmentEditMode::Create;
            require(workspace::commit_edge_treatment(live,engine,part.document_id,fillet,mode),
                "Changed conical runout Fillet did not commit");
            const auto& body=session.calculated_boundaries().back();
            require(body.calculation_errors.empty()&&BRepCheck_Analyzer(kernel::read_calculated_body_shape(body)).IsValid(),
                "Conical runout Fillet produced invalid geometry");
            const auto deviation=wire_boundary_deviation(wire,body);
            require(!wire.edges.empty()&&deviation<1.e-5,"Conical runout wire is not on its exact boundary");
            const auto revision=session.revision(),count=kernel::body_calculation_count.load();
            require(!workspace::commit_edge_treatment(live,engine,part.document_id,fillet,workspace::EdgeTreatmentEditMode::Replace),
                "Unchanged conical runout Fillet reported a change");
            require(session.revision()==revision&&kernel::body_calculation_count.load()==count,
                "Unchanged conical runout Fillet calculated or committed");
            const auto shape=body.kernel_shape;
            require(session.undo()&&session.redo(),"Conical runout Fillet Undo/Redo failed");
            require(session.calculated_boundaries().back().kernel_shape==shape&&kernel::body_calculation_count.load()==count,
                "Conical runout Fillet Undo/Redo changed geometry");
            std::cout<<"Conical runout rotation="<<rotation<<" reverse="<<reverse<<" R="<<radius
                <<" deviation="<<deviation<<std::endl;
        }
        const auto file=directory/("conical-runout-"+std::to_string(int(rotation))+(reverse?"-reversed":"")+".prtz");
        session.document().save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> restored;
        auto reopened=document::PartDocument::load(file,&restored);
        require(reopened.history==session.document().history&&!restored.empty(),"Conical runout reopen lost its history");
        workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;
        const auto fresh=workspace::calculate_part(engine,reopened,nullptr,policy);
        require(!fresh.empty()&&fresh.back().calculation_errors.empty(),"Conical runout cold regeneration failed");
        auto before=restored.back(),after=fresh.back();engine.ensure_body_properties(before);engine.ensure_body_properties(after);
        near(before.volume,after.volume);
        std::ofstream(directory/"conical-runout-owner.txt")<<fillet.id;
    }
}
