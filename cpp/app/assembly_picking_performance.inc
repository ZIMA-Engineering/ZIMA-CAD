// Compare the complete ordered picker against its exhaustive implementation
// on the actually displayed Assembly. Timings exclude loading and the oracle.
int verify_visible_reference_comparison(viewer::MeshView& view) {
    using viewer::CandidateKind;using viewer::SelectionFilter;
    const auto revision=view.base_mesh_revision();
    const auto calculations=kernel::body_calculation_count.load();
    view.set_selection_contract({CandidateKind::Face,CandidateKind::Edge,CandidateKind::Vertex,
        CandidateKind::Axis,CandidateKind::Plane,CandidateKind::SketchPoint,CandidateKind::SketchCurve,CandidateKind::SketchSegment});
    view.set_display_mode(viewer::DisplayMode::ShadedWithEdges);
    std::vector<QPointF> samples;
    const viewer::PickingIndex index(view.mesh());
    for(int y=0;y<13;++y)for(int x=0;x<13;++x) {
        const QPointF pixel{view.width()*(x+.5)/13,view.height()*(y+.5)/13};
        const auto ray=view.ray_at(pixel);
        if(ray&&!viewer::ordered_ray_candidates(view.mesh(),ray->first,ray->second,true,&index).empty())samples.push_back(pixel);
    }
    if(samples.empty())throw std::runtime_error("Visibility comparison has no material samples");
    const bool hotspot=qEnvironmentVariableIsSet("ZIMA_VERIFY_VISIBLE_REFERENCE_HOTSPOT");
    if(hotspot)samples={QPointF{view.width()*.5,view.height()*5.5/13}};
    for(const auto filter:{SelectionFilter::All,SelectionFilter::Faces,SelectionFilter::Curves,SelectionFilter::Points}) {
        view.set_selection_filter(filter);
        for(const bool visible:{false,true}) {
            if(hotspot&&!visible)continue;
            view.set_visible_reference_selection(visible);
            std::vector<double> timings;std::size_t count=0;
            for(const auto& pixel:samples) {
                QElapsedTimer preparation;preparation.start();
                const auto expected=view.selection_candidates_at(pixel);
                if(preparation.elapsed()>200)std::cout<<"Reference cold query enabled="<<visible
                    <<" filter="<<static_cast<int>(filter)<<" pixel="<<pixel.x()<<','<<pixel.y()
                    <<" ms="<<preparation.elapsed()<<std::endl;
                for(int repeat=0;repeat<(hotspot?1:3);++repeat) {
                    QElapsedTimer timer;timer.start();const auto actual=view.selection_candidates_at(pixel);
                    timings.push_back(timer.nsecsElapsed()/1e6);count+=actual.size();
                    if(actual!=expected)throw std::runtime_error("Visible reference order changed without input changes");
                }
            }
            std::ranges::sort(timings);
            std::cout<<"Assembly visible reference comparison: enabled="<<visible<<" filter="<<static_cast<int>(filter)
                <<" triangles="<<view.mesh().triangles.size()/3<<" rays="<<samples.size()<<" candidates="<<count
                <<" median_ms="<<timings[timings.size()/2]<<" p95_ms="<<timings[timings.size()*95/100]
                <<" max_ms="<<timings.back()<<std::endl;
        }
    }
    if(view.base_mesh_revision()!=revision||kernel::body_calculation_count.load()!=calculations)
        throw std::runtime_error("Visible reference picking republished or calculated material");
    std::cout<<"Visibility comparison measures prepared View queries, excluding painting and command validation\n";
    return 0;
}

int verify_assembly_picking_performance(viewer::MeshView& view,
        std::vector<std::vector<viewer::ViewerCandidate>>* sweep_oracle=nullptr) {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_VISIBLE_REFERENCE_COMPARISON"))return verify_visible_reference_comparison(view);
    const auto& mesh=view.mesh();
    kernel::ViewerMesh references;
    const auto& r=mesh.original_references;
    references.vertices=r.vertices;references.triangles=r.triangles;
    references.triangle_references=r.triangle_references;references.edges=r.edges;
    references.points=r.points;references.axes=r.axes;
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> rays;
    std::vector<QPointF> pixels;
    for(int y=0;y<7;++y)for(int x=0;x<7;++x)
        if(const QPointF pixel{view.width()*(x+.5)/7,view.height()*(y+.5)/7};const auto ray=view.ray_at(pixel))
            {rays.push_back(*ray);pixels.push_back(pixel);}
    const double tolerance=view.world_tolerance_for_pixels(5);
    std::vector<double> builds;
    std::optional<viewer::PickingIndex> display_index,reference_index;
    for(int repeat=0;repeat<3;++repeat) {
        display_index.reset();reference_index.reset();
        QElapsedTimer timer;timer.start();
        display_index.emplace(mesh);reference_index.emplace(references);
        builds.push_back(timer.nsecsElapsed()/1e6);
    }
    std::ranges::sort(builds);
    std::vector<double> picks,cached_picks,view_queries;
    QElapsedTimer metadata_timer;metadata_timer.start();
    const viewer::PickingMetadata metadata(mesh,references,&*display_index,&*reference_index);
    const double metadata_ms=metadata_timer.nsecsElapsed()/1e6;
    const auto revision=view.base_mesh_revision();
    const auto calculations=kernel::body_calculation_count.load();
    const bool timing_only=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PICKING_TIMING_ONLY");
    std::size_t candidates{},triangle_slots{},face_runs{},longest_run{},run{};
    const kernel::FaceReference* previous{};
    for(const auto& face:mesh.triangle_references) {
        if(!previous||previous->owner_id!=face.owner_id||previous->semantic_key!=face.semantic_key||previous->instance_path!=face.instance_path)
            {++face_runs;run=0;}
        longest_run=std::max(longest_run,++run);previous=&face;
    }
    const bool compare_sweep=sweep_oracle&&!sweep_oracle->empty();
    std::size_t ray_index{};
    for(const auto& [origin,direction]:rays) {
        const auto expected=compare_sweep? sweep_oracle->at(ray_index):timing_only
            ?viewer::ordered_viewer_candidates(mesh,references,origin,direction,tolerance,false,false,false,&*display_index,&*reference_index,{},&metadata)
            :viewer::ordered_viewer_candidates(mesh,references,origin,direction,tolerance,false,false,false);
        if(sweep_oracle&&!compare_sweep)sweep_oracle->push_back(expected);
        ++ray_index;
        for(int repeat=0;repeat<3;++repeat) {
            QElapsedTimer timer;timer.start();
            const auto actual=viewer::ordered_viewer_candidates(mesh,references,origin,direction,tolerance,false,false,false,
                &*display_index,&*reference_index);
            picks.push_back(timer.nsecsElapsed()/1e6);
            if(actual!=expected)throw std::runtime_error("Assembly picker changed complete ordered candidates");
            timer.restart();
            const auto cached=viewer::ordered_viewer_candidates(mesh,references,origin,direction,tolerance,false,false,false,
                &*display_index,&*reference_index,{},&metadata);
            cached_picks.push_back(timer.nsecsElapsed()/1e6);
            if(cached!=expected)throw std::runtime_error("Assembly cached metadata changed complete ordered candidates");
        }
        candidates+=expected.size();
        triangle_slots+=display_index->triangles(origin,direction).size()+reference_index->triangles(origin,direction).size();
    }
    if(!compare_sweep)for(const auto& pixel:pixels)for(int repeat=0;repeat<3;++repeat) {
        QElapsedTimer timer;timer.start();
        const auto offered=view.selection_candidates_at(pixel);
        view_queries.push_back(timer.nsecsElapsed()/1e6);
    }
    if(view.base_mesh_revision()!=revision||kernel::body_calculation_count.load()!=calculations)
        throw std::runtime_error("Assembly picking republished or calculated material");
    std::ranges::sort(picks);
    std::ranges::sort(cached_picks);std::ranges::sort(view_queries);
    std::cout<<"Assembly picking: triangles="<<mesh.triangles.size()/3<<" face_runs="<<face_runs
        <<" largest_face_run="<<longest_run<<" build_median_ms="<<builds[1]
        <<" pick_median_ms="<<picks.at(picks.size()/2)<<" pick_p95_ms="<<picks.at(picks.size()*95/100)
        <<" pick_max_ms="<<picks.back()<<" rays="<<rays.size()<<" candidates="<<candidates<<" exact_triangle_slots="<<triangle_slots
        <<(compare_sweep?"; complete ordered candidates match fixed scene baseline\n":timing_only?"; cached/uncached ordered candidates equal (timing-only run)\n":
            "; complete ordered candidates match exhaustive oracle\n");
    std::cout<<"Assembly picking cached: metadata_ms="<<metadata_ms<<" query_median_ms="<<cached_picks.at(cached_picks.size()/2)
        <<" query_p95_ms="<<cached_picks.at(cached_picks.size()*95/100);
    if(!view_queries.empty())std::cout<<" view_query_median_ms="<<view_queries.at(view_queries.size()/2)
        <<" view_query_p95_ms="<<view_queries.at(view_queries.size()*95/100);
    std::cout<<"; query-only timings exclude painting\n";
    return 0;
}
int verify_assembly_picking_sweep(viewer::MeshView& view) {
    const auto old_limit=qgetenv("ZIMA_VERIFY_PICKING_REGION_LIMIT"),old_occurrence=qgetenv("ZIMA_VERIFY_PICKING_OCCURRENCE_REGIONS");
    const auto restore=qScopeGuard([&] {
        if(old_limit.isNull())qunsetenv("ZIMA_VERIFY_PICKING_REGION_LIMIT");else qputenv("ZIMA_VERIFY_PICKING_REGION_LIMIT",old_limit);
        if(old_occurrence.isNull())qunsetenv("ZIMA_VERIFY_PICKING_OCCURRENCE_REGIONS");else qputenv("ZIMA_VERIFY_PICKING_OCCURRENCE_REGIONS",old_occurrence);
    });
    std::vector<std::vector<viewer::ViewerCandidate>> oracle;
    for(const auto [occurrence,limit]:std::array<std::pair<bool,const char*>,8>{
            {{false,"64"},{false,"1"},{true,"64"},{false,"256"},{false,"1000000000"},
             {true,"256"},{true,"4096"},{true,"1000000000"}}}) {
        qputenv("ZIMA_VERIFY_PICKING_REGION_LIMIT",limit);
        qputenv("ZIMA_VERIFY_PICKING_OCCURRENCE_REGIONS",occurrence?"1":"0");
        std::cout<<"Picking policy: "<<(occurrence?"occurrence":"face")<<" limit="<<limit<<std::endl;
        verify_assembly_picking_performance(view,&oracle);
    }
    return 0;
}
