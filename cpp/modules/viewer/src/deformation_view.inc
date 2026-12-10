// Included after MeshView::Impl. A private deformation presentation retains its
// stationary buffers, native identities and camera. It exposes controls only;
// its displaced triangles are never a source of exact modeling references.
bool MeshView::deformation_active() const {return bool(impl_->deformation);}

bool MeshView::begin_deformation(DeformationRange range,const kernel::ViewerMesh& region) {
    if(impl_->deformation||impl_->rigid_motion||!isValid()||!impl_->program.isLinked()||
        impl_->editing_sketch_layer||impl_->command_references||!impl_->scalar_values.empty()||
        !impl_->result_displacements.empty()||region.triangles.empty()||!region.images.empty()||
        region.triangle_references.size()*3!=region.triangles.size())return false;
    const auto& mesh=impl_->mesh;
    const auto fits=[](std::size_t start,std::size_t count,std::size_t size){return start<=size&&count<=size-start;};
    if(!fits(range.vertex,region.vertices.size(),mesh.vertices.size())||
        !fits(range.triangle,region.triangle_references.size(),mesh.triangle_references.size())||
        !fits(range.edge,region.edges.size(),mesh.edges.size())||!fits(range.point,region.points.size(),mesh.points.size()))return false;
    for(std::size_t i=0;i<region.triangles.size();++i)if(region.triangles[i]>=region.vertices.size()||
        mesh.triangles[3*range.triangle+i]!=region.triangles[i]+range.vertex)return false;
    for(std::size_t i=0;i<region.triangle_references.size();++i)
        if(!region.triangle_references[i].valid()||mesh.triangle_references[range.triangle+i]!=region.triangle_references[i])return false;
    for(std::size_t i=0;i<region.edges.size();++i)if(region.edges[i].overlay||region.edges[i].annotation||
        mesh.edges[range.edge+i].reference!=region.edges[i].reference||mesh.edges[range.edge+i].points!=region.edges[i].points)return false;
    if(!std::equal(region.vertices.begin(),region.vertices.end(),mesh.vertices.begin()+range.vertex))return false;
    makeCurrent();upload_mesh();doneCurrent();
    auto state=std::make_unique<Impl::Deformation>();state->range=range;state->nominal=region;
    for(std::size_t i=0;i<mesh.vertices.size();++i)
        if(i<range.vertex||i>=range.vertex+region.vertices.size())state->stationary_bounds.include(mesh.vertices[i]);
    for(std::size_t i=0;i<mesh.edges.size();++i)if(i<range.edge||i>=range.edge+region.edges.size())
        for(auto point:mesh.edges[i].points)state->stationary_bounds.include(point);
    for(const auto& image:mesh.images)for(auto point:image.surface_vertices)state->stationary_bounds.include(point);
    for(std::size_t i=0;i<impl_->line_mesh_edge_indices.size();++i) {
        const auto edge=impl_->line_mesh_edge_indices[i];
        if(edge>=range.edge&&edge<range.edge+region.edges.size())state->lines.emplace_back(i,edge-range.edge);
    }
    for(std::size_t i=0;i<impl_->smooth_silhouette_triangles.size();++i) {
        const auto triangle=impl_->smooth_silhouette_triangles[i].source_triangle;
        if(triangle>=range.triangle&&triangle<range.triangle+region.triangle_references.size())state->smooth.emplace_back(i,triangle-range.triangle);
    }
    auto smooth=state->smooth.begin();
    for(std::size_t b=0;b<impl_->smooth_silhouette_blocks.size();++b) {
        const auto& block=impl_->smooth_silhouette_blocks[b];
        while(smooth!=state->smooth.end()&&smooth->first<block.begin)++smooth;
        if(smooth!=state->smooth.end()&&smooth->first<block.end)state->blocks.push_back(b);
    }
    state->resume_selection=!impl_->suspended_selection_kinds.has_value();impl_->deformation=std::move(state);
    set_selection_suspended(true);impl_->relation_marks->labels.clear();impl_->relation_marks->update();update();return true;
}

bool MeshView::set_deformed_region(const kernel::ViewerMesh& region) {
    auto* state=impl_->deformation.get();if(!state||impl_->gpu_dirty||!isValid())return false;
    const auto& nominal=state->nominal;const auto range=state->range;
    if(region.vertices.size()!=nominal.vertices.size()||region.triangles!=nominal.triangles||
        region.triangle_references!=nominal.triangle_references||region.edges.size()!=nominal.edges.size()||
        region.points.size()!=nominal.points.size())return false;
    const auto finite=[](kernel::Vec3 p){const auto limit=double(std::numeric_limits<float>::max())/4;
        return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<limit&&std::abs(p.y)<limit&&std::abs(p.z)<limit;};
    if(!std::ranges::all_of(region.vertices,finite))return false;
    for(std::size_t i=0;i<region.edges.size();++i) {
        const auto& edge=region.edges[i];const auto& source=nominal.edges[i];
        if(edge.reference!=source.reference||edge.points.size()!=source.points.size()||
            !std::ranges::all_of(edge.points,finite))return false;
    }
    for(std::size_t i=0;i<region.points.size();++i)
        if(region.points[i].reference!=nominal.points[i].reference||!finite(region.points[i].position))return false;
    const auto triangles=shaded_triangle_vertices(region);
    const auto smooth=zima::viewer::smooth_silhouette_triangles(region,triangles);
    if(triangles.size()!=region.triangles.size()*6||smooth.size()!=region.triangle_references.size())return false;
    std::vector<float> wire;
    std::vector<std::pair<std::size_t,std::size_t>> segments;
    for(const auto [line,edge]:state->lines) {
        const auto begin=wire.size();const auto& points=region.edges[edge].points;
        for(std::size_t i=1;i<points.size();++i)for(auto p:{points[i-1],points[i]})
            wire.insert(wire.end(),{float(p.x),float(p.y),float(p.z),0,0,1});
        if(wire.size()-begin!=std::size_t(impl_->line_ranges[line].second)*6)return false;
        segments.emplace_back(begin,wire.size()-begin);
    }
    // Validation and preparation above are atomic with respect to the accepted
    // frame. Only position/normal buffer ranges change; no reference index or
    // source geometry is regenerated during the gesture.
    std::copy(region.vertices.begin(),region.vertices.end(),impl_->mesh.vertices.begin()+range.vertex);
    for(std::size_t i=0;i<region.edges.size();++i)
        std::copy(region.edges[i].points.begin(),region.edges[i].points.end(),impl_->mesh.edges[range.edge+i].points.begin());
    for(std::size_t i=0;i<region.points.size();++i)impl_->mesh.points[range.point+i].position=region.points[i].position;
    for(const auto [index,triangle]:state->smooth) {
        impl_->smooth_silhouette_triangles[index]=smooth[triangle];
        impl_->smooth_silhouette_triangles[index].source_triangle+=range.triangle;
    }
    for(const auto index:state->blocks) {
        const auto old=impl_->smooth_silhouette_blocks[index];
        auto blocks=zima::viewer::smooth_silhouette_blocks(std::span(impl_->smooth_silhouette_triangles).subspan(old.begin,old.end-old.begin));
        auto block=blocks.front();block.begin=old.begin;block.end=old.end;impl_->smooth_silhouette_blocks[index]=block;
    }
    if(auto* rigid=impl_->rigid_motion.get()) {
        // Deform in the construction frame, then let the existing occurrence
        // palette apply rigid motion. Neither transform is baked in twice.
        rigid->source_bounds=rigid->stationary_source_bounds;
        for(std::size_t t=0;t<region.triangle_references.size();++t) {
            auto& bounds=rigid->source_bounds[rigid->triangles[range.triangle+t]];
            for(unsigned c=0;c<3;++c)bounds.include(region.vertices[region.triangles[3*t+c]]);
        }
        for(const auto& edge:region.edges)for(auto p:edge.points)rigid->source_bounds[rigid->slot(edge.reference.instance_path)].include(p);
        for(auto& group:rigid->smooth_groups)for(auto& block:group.blocks) {
            const auto first=std::lower_bound(state->smooth.begin(),state->smooth.end(),block.begin,
                [](const auto& entry,std::size_t index){return entry.first<index;});
            if(first==state->smooth.end()||first->first>=block.end)continue;
            const auto begin=block.begin,end=block.end;
            auto updated=zima::viewer::smooth_silhouette_blocks(std::span(impl_->smooth_silhouette_triangles).subspan(begin,end-begin));
            block=updated.front();block.begin=begin;block.end=end;
        }
        rigid->bounds={};for(std::size_t i=0;i<rigid->poses.size();++i)if(rigid->source_bounds[i].valid)
            for(auto p:rigid->source_bounds[i].corners())rigid->bounds.include(rigid->poses[i].point(p));
    }
    impl_->dimension_bounds=state->stationary_bounds;
    for(auto p:region.vertices)impl_->dimension_bounds.include(p);
    for(const auto& edge:region.edges)for(auto p:edge.points)impl_->dimension_bounds.include(p);
    makeCurrent();impl_->vertices.bind();impl_->vertices.write(int(range.triangle*18*sizeof(float)),triangles.data(),int(triangles.size()*sizeof(float)));impl_->vertices.release();
    impl_->lines.bind();
    for(std::size_t i=0;i<state->lines.size();) {
        const auto begin=segments[i].first,first=std::size_t(impl_->line_ranges[state->lines[i].first].first)*6;
        auto count=segments[i].second;++i;
        while(i<state->lines.size()&&std::size_t(impl_->line_ranges[state->lines[i].first].first)*6==first+count)count+=segments[i++].second;
        impl_->lines.write(int(first*sizeof(float)),wire.data()+begin,int(count*sizeof(float)));
    }
    impl_->lines.release();doneCurrent();
    impl_->silhouette_view_direction.reset();
    setProperty("deformationUpdateCount",property("deformationUpdateCount").toULongLong()+1);
    setProperty("deformationUploadBytes",property("deformationUploadBytes").toULongLong()+(triangles.size()+wire.size())*sizeof(float));
    update();return true;
}

void MeshView::end_deformation() {
    if(!impl_->deformation)return;
    end_rigid_motion();
    set_motion_control_callbacks({},{},{},{});
    static_cast<void>(set_deformed_region(impl_->deformation->nominal));
    const bool resume=impl_->deformation->resume_selection;impl_->deformation.reset();
    if(resume)set_selection_suspended(false);update();
}

bool MeshView::replace_deformation_scene(kernel::ViewerMesh scene,DeformationRange range,const kernel::ViewerMesh& region) {
    if(!impl_->deformation)return false;
    const auto previous_scene=impl_->mesh;const auto previous_range=impl_->deformation->range;
    auto previous_region=impl_->deformation->nominal;
    std::copy_n(impl_->mesh.vertices.begin()+previous_range.vertex,previous_region.vertices.size(),previous_region.vertices.begin());
    for(std::size_t i=0;i<previous_region.edges.size();++i)previous_region.edges[i].points=impl_->mesh.edges[previous_range.edge+i].points;
    for(std::size_t i=0;i<previous_region.points.size();++i)previous_region.points[i].position=impl_->mesh.points[previous_range.point+i].position;
    auto provider=std::move(impl_->motion_control);auto begin=std::move(impl_->motion_control_begin);
    auto move=std::move(impl_->motion_control_move);auto finish=std::move(impl_->motion_control_finish);
    const bool dragging=std::exchange(impl_->motion_control_dragging,false);
    std::vector<std::string> paths;std::vector<kernel::RigidTransform> poses;
    if(impl_->rigid_motion){paths=impl_->rigid_motion->paths;poses.assign(impl_->rigid_motion->poses.begin()+1,impl_->rigid_motion->poses.end());}
    const auto restore_rigid=[&]{return paths.empty()||(begin_rigid_motion(paths)&&set_rigid_motion_poses(poses));};
    set_mesh(std::move(scene),false);const bool accepted=begin_deformation(range,region)&&restore_rigid();
    if(!accepted){set_mesh(previous_scene,false);if(begin_deformation(previous_range,previous_region))static_cast<void>(restore_rigid());}
    set_motion_control_callbacks(std::move(provider),std::move(begin),std::move(move),std::move(finish));
    impl_->motion_control_dragging=dragging&&deformation_active();return accepted;
}
