void verify_symmetric_dimensions(const std::filesystem::path& directory) {
    using namespace drawing;
    unsigned count{};
    for(double angle:{0.,10.,20.,35.})for(bool horizontal:{false,true})for(bool reverse:{false,true})for(double scale:{.25,1.,4.}) {
        auto view=test::symmetric_dimension_view(angle,horizontal);view.scale=scale;
        auto curves=projected_measurement_curves(view);
        const auto first=std::ranges::find_if(curves,[&](const auto& c){return c.source.semantic_key==(reverse?"right":"left");});
        const auto second=std::ranges::find_if(curves,[&](const auto& c){return c.source.semantic_key==(reverse?"left":"right");});
        const auto axis=std::ranges::find_if(curves,[](const auto& c){return c.axis&&c.line;});
        require(first!=curves.end()&&second!=curves.end()&&axis!=curves.end(),"Symmetry fixture references missing");
        auto half=make_drawing_dimension(view.id,angle?DrawingDimensionKind::Angular:DrawingDimensionKind::Linear);
        half.attachments={{DimensionAttachmentKind::Line,first->source,{},.6},{DimensionAttachmentKind::Line,axis->source,{},.6}};
        const auto full=make_symmetric_dimension(view,half,{DimensionAttachmentKind::Line,second->source,{},.6});
        require(full&&full->symmetry_axis==axis->source,"Outline-axis-outline did not create a symmetric dimension");
        auto dimension=*full;
        const auto verify=[&](const auto& v,const auto& d,double expected){
            const auto e=evaluate_drawing_dimension(v,d);
            require(e.state==MeasurementState::Resolved&&e.presentations.size()==1&&std::abs(e.presentations.front().value-expected)<1e-8,"Symmetric dimension did not measure both real supports");
        };
        verify(view,dimension,angle?2*angle:20);
        for(const auto delta:std::array<Point2,3>{{{2,3},{-4,2},{3,-1}}}) {
            const auto before=evaluate_drawing_dimension(view,dimension).presentations.front();
            drag_drawing_dimension(view,dimension,0,0,delta);
            const auto after=evaluate_drawing_dimension(view,dimension).presentations.front();
            require(before.label_position!=after.label_position,"Symmetric text drag did not move");
            verify(view,dimension,angle?2*angle:20);
        }
        auto changed=test::symmetric_dimension_view(angle?angle+3:0,horizontal,12);changed.scale=scale;
        verify(changed,dimension,angle?2*(angle+3):24);
        refresh_drawing_dimension(changed,dimension);const auto cached=dimension.segments.front().last_presentation;
        auto broken=changed;auto geometry=*changed.measurement_geometry;
        auto& curve=geometry.curves.front();for(auto& p:curve.points)if(horizontal)p.y-=.2;else p.x-=.2;
        broken.measurement_geometry=share_measurement_geometry(std::move(geometry));
        const auto asymmetric=evaluate_drawing_dimension(broken,dimension);
        require(asymmetric.state==MeasurementState::Unresolved&&asymmetric.presentations.front()==*cached,"Lost symmetry silently doubled half a width or lost cached presentation");
        broken=changed;broken.model_annotations.clear();
        require(evaluate_drawing_dimension(broken,dimension).state==MeasurementState::Unresolved,"Missing symmetry axis remained valid");
        verify(changed,dimension,angle?2*(angle+3):24);
        auto document=DrawingDocument::create_default();document.sheets.front().views={changed};document.sheets.front().dimensions={dimension};
        const auto path=directory/("symmetric-"+std::to_string(count++)+".drwz");document.save(path);const auto loaded=DrawingDocument::load(path);
        require(loaded.sheets.front().dimensions.front()==dimension,"Symmetry reference/layout changed on native reopen");
        verify(loaded.sheets.front().views.front(),loaded.sheets.front().dimensions.front(),angle?2*(angle+3):24);
    }
    std::cout<<count<<" symmetric dimension cases: geometry, source changes, drags, missing references and native reopen passed\n";
}
