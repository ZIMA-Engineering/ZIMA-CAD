// Real native sources: one Part, two occurrences in a subassembly, and a
// translated parent Assembly. The disk Part deliberately lags unsaved edits.
void verify_associative_assembly(const kernel::OcctKernel& kernel,fs::path directory) {
    auto part=document::PartDocument::create_default();
    part.history={test::rectangular_feature(part,{20,10,6})};
    auto boundaries=kernel.evaluate_history(part.kernel_operations());
    const auto part_path=directory/"associative-part.prtz";
    const auto nested_path=directory/"associative-nested.asmz";
    const auto root_path=directory/"associative-root.asmz";
    const auto drawing_path=directory/"associative.drwz";
    part.save(part_path,boundaries);
    auto nested=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence(
            "Repeated Part",part.document_id,part_path,boundaries.back());
        occurrence.placement.x=80*i;
        nested.components.push_back(std::move(occurrence));
    }
    nested.save(nested_path);
    auto root=assembly::AssemblyDocument::create_default();
    auto occurrence=assembly::AssemblyDocument::create_assembly_occurrence(
        "Nested",nested.document_id,nested_path,nested);
    occurrence.placement.x=17;occurrence.placement.y=-13;
    root.components.push_back(std::move(occurrence));root.save(root_path);
    workspace::Workspace live;
    live.add_part(part,boundaries,part_path);live.add_assembly(nested,nested_path);live.add_assembly(root,root_path);
    auto doc=drawing::DrawingDocument::create_default();
    workspace::DrawingProjection projection(&live,drawing_path);
    for(const auto& [id,path]:std::vector<std::pair<std::string,fs::path>>{
            {part.document_id,part_path},{nested.document_id,nested_path},{root.document_id,root_path}}) {
        auto view=drawing::DrawingDocument::create_view(id,path,{});
        view.camera={{1,0,0},{0,1,0},{0,0,1}};
        projection.project(view,{.interactive=true});
        std::set<std::string> measured_occurrences;
        for(const auto& curve:view.measurement_geometry->curves) {
            if(curve.points.size()<2||std::abs(std::abs(curve.points.front().x-curve.points.back().x)-20)>1e-8||
                    std::abs(curve.points.front().y-curve.points.back().y)>1e-8)continue;
            if(!measured_occurrences.insert(curve.source.instance_path).second)continue;
            auto dimension=drawing::make_drawing_dimension(view.id);
            dimension.direction=drawing::DimensionDirection::Horizontal;
            dimension.attachments={{drawing::DimensionAttachmentKind::CurvePoint,curve.source,{},0},
                {drawing::DimensionAttachmentKind::CurvePoint,curve.source,{},1}};
            drawing::refresh_drawing_dimension(view,dimension);
            doc.sheets.front().dimensions.push_back(std::move(dimension));
        }
        require(measured_occurrences.size()==(id==part.document_id?1:2),
            "Associativity fixture did not bind each repeated occurrence separately");
        doc.sheets.front().views.push_back(std::move(view));
    }
    const auto original_dimensions=doc.sheets.front().dimensions;
    const auto verify=[&](const drawing::DrawingDocument& current,double expected) {
        const auto& dimensions=current.sheets.front().dimensions;
        require(dimensions.size()==5,"Associative refresh dropped dimensions");
        for(std::size_t i=0;i<dimensions.size();++i) {
            require(dimensions[i].id==original_dimensions[i].id&&
                dimensions[i].attachments==original_dimensions[i].attachments,
                "Associative refresh rebound a dimension to another occurrence or curve");
            const auto measured=drawing::evaluate_drawing_dimension(*current.find_view(dimensions[i].view_id),dimensions[i]);
            require(measured.state==drawing::MeasurementState::Resolved&&measured.presentations.size()==1,
                "Associative assembly dimension became unresolved");
            if(std::abs(measured.presentations.front().value-expected)>1e-6)
                throw std::runtime_error("Associative dimension "+std::to_string(i)+" source "+
                    current.find_view(dimensions[i].view_id)->source_path.string()+" expected "+
                    std::to_string(expected)+", got "+std::to_string(measured.presentations.front().value));
        }
    };
    verify(doc,20);live.add_drawing(doc,drawing_path);live.activate(doc.document_id);live.display_top_level(doc.document_id);
    command_host::Host host(live,kernel,directory);
    const auto refresh=[&](double expected) {
        const auto count=kernel::body_calculation_count.load();
        const auto part_revision=live.open_part(part.document_id)->session.revision();
        const auto nested_revision=live.open_assembly(nested.document_id)->session.revision();
        const auto root_revision=live.open_assembly(root.document_id)->session.revision();
        const auto started=std::chrono::steady_clock::now();run(host,"regenerate");
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        require(kernel::body_calculation_count.load()==count,"Drawing association refresh recalculated source material");
        require(live.open_part(part.document_id)->session.revision()==part_revision&&
                live.open_assembly(nested.document_id)->session.revision()==nested_revision&&
                live.open_assembly(root.document_id)->session.revision()==root_revision,
            "Drawing refresh changed source history");
        verify(live.open_drawing(doc.document_id)->document(),expected);
        std::cout<<"Associative Part/subassembly/Assembly refresh: "<<elapsed<<" ms, width "<<expected<<", 5 dimensions, 0 body calculations\n";
    };
    double previous=20;
    for(const double size:{30.,14.,40.}) {
        auto changed=live.open_part(part.document_id)->session.document();
        test::resize_rectangular_feature(changed,changed.history.front(),{size,10,6});
        live.open_part(part.document_id)->session.commit(changed,kernel.evaluate_history(changed.kernel_operations()));
        verify(live.open_drawing(doc.document_id)->document(),previous);
        refresh(size);run(host,"undo");verify(live.open_drawing(doc.document_id)->document(),previous);
        run(host,"redo");verify(live.open_drawing(doc.document_id)->document(),size);
        require(live.open_part(part.document_id)->session.undo(),"Source Undo failed");refresh(previous);
        require(live.open_part(part.document_id)->session.redo(),"Source Redo failed");refresh(size);
        previous=size;
    }
    // A constant width alone cannot detect stale occurrence placement. Check
    // both actual witness origins for the moved and unaffected occurrences.
    const auto witnesses=[&](const drawing::DrawingDocument& current) {
        std::vector<std::array<kernel::Vec3,2>> result;
        for(const auto& dimension:current.sheets.front().dimensions) {
            const auto evaluation=drawing::evaluate_drawing_dimension(*current.find_view(dimension.view_id),dimension);
            require(evaluation.state==drawing::MeasurementState::Resolved&&evaluation.presentations.size()==1,
                "Cannot resolve relocation witness fixture");
            const auto& value=evaluation.presentations.front();
            result.push_back({value.witness_first,value.witness_second});
        }
        return result;
    };
    const auto before_move=witnesses(live.open_drawing(doc.document_id)->document());
    const auto verify_move=[&](const drawing::DrawingDocument& current,bool relocated) {
        const auto after=witnesses(current);
        for(std::size_t i=0;i<after.size();++i) {
            const auto path=assembly::InstancePath::decode(original_dimensions[i].attachments.front().reference.instance_path);
            const bool moves=relocated&&!path.occurrence_ids.empty()&&path.occurrence_ids.back()==nested.components[1].occurrence_id;
            for(std::size_t endpoint=0;endpoint<2;++endpoint) {
                require(std::abs(after[i][endpoint].x-before_move[i][endpoint].x-(moves?23:0))<1e-7&&
                    std::abs(after[i][endpoint].y-before_move[i][endpoint].y-(moves?7:0))<1e-7&&
                    std::abs(after[i][endpoint].z-before_move[i][endpoint].z)<1e-7,
                    "Dimension witness did not follow only its own relocated occurrence");
            }
        }
    };
    auto moved=live.open_assembly(nested.document_id)->session.document();
    moved.components[1].placement.x+=23;moved.components[1].placement.y+=7;
    live.open_assembly(nested.document_id)->session.commit(std::move(moved));refresh(40);
    verify_move(live.open_drawing(doc.document_id)->document(),true);
    require(live.open_assembly(nested.document_id)->session.undo(),"Occurrence relocation Undo failed");refresh(40);
    verify_move(live.open_drawing(doc.document_id)->document(),false);
    require(live.open_assembly(nested.document_id)->session.redo(),"Occurrence relocation Redo failed");refresh(40);
    verify_move(live.open_drawing(doc.document_id)->document(),true);
    auto* source=live.open_part(part.document_id);
    source->session.document().save(part_path,source->session.calculated_boundaries());
    live.refresh_source_geometry();
    live.open_assembly(nested.document_id)->session.document().save(nested_path);
    live.open_assembly(root.document_id)->session.document().save(root_path);
    live.open_drawing(doc.document_id)->document().save(drawing_path);
    auto reopened=drawing::DrawingDocument::load(drawing_path);verify(reopened,40);verify_move(reopened,true);
    const auto count=kernel::body_calculation_count.load();
    require(workspace::regenerate_drawing_views(reopened,nullptr,drawing_path)==3,"Closed-source refresh lost a view");
    verify(reopened,40);verify_move(reopened,true);
    require(kernel::body_calculation_count.load()==count,"Closed-source refresh regenerated material");
}
