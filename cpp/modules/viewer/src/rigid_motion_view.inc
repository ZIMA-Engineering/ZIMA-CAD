// Included after MeshView::Impl. Manual mode owns a control-only selection
// contract; native construction/reference packets are never transformed in place.
bool MeshView::rigid_motion_active() const { return bool(impl_->rigid_motion); }

bool MeshView::begin_rigid_motion(std::vector<std::string> paths) {
    if(impl_->rigid_motion||paths.empty()||!isValid()||!impl_->program.isLinked()||
        !impl_->result_displacements.empty()||!impl_->scalar_values.empty()||
        impl_->editing_sketch_layer||impl_->command_references)return false;
    const auto valid_path=[](std::string_view path) {
        if(path.empty())return false;
        while(!path.empty()) {
            const auto colon=path.find(':');if(colon==std::string_view::npos||colon==0)return false;
            std::size_t count=0;
            for(std::size_t i=0;i<colon;++i) {
                const auto c=path[i];if(c<'0'||c>'9'||count>path.size()/10)return false;
                count=count*10+std::size_t(c-'0');
            }
            path.remove_prefix(colon+1);if(count==0||count>path.size())return false;
            path.remove_prefix(count);
        }
        return true;
    };
    for(std::size_t i=0;i<paths.size();++i) {
        if(!valid_path(paths[i]))return false;
        for(std::size_t j=0;j<i;++j)
            if(paths[i].starts_with(paths[j])||paths[j].starts_with(paths[i]))return false;
    }
    if(impl_->mesh.triangle_references.size()!=impl_->mesh.triangles.size()/3)return false;
    for(auto vertex:impl_->mesh.triangles)if(vertex>=impl_->mesh.vertices.size())return false;
    makeCurrent();GLint maximum{};glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);
    if(paths.size()+1>std::size_t(maximum)){doneCurrent();return false;}
    upload_mesh();
    auto state=std::make_unique<Impl::RigidMotion>();state->paths=std::move(paths);
    state->poses.resize(state->paths.size()+1);state->source_bounds.resize(state->poses.size());
    if(impl_->deformation)state->stationary_source_bounds.resize(state->poses.size());
    state->triangles.reserve(impl_->mesh.triangle_references.size());
    std::vector<float> triangles,lines;triangles.reserve(impl_->mesh.triangles.size());
    lines.reserve(impl_->line_vertex_count);
    // A read-only slot lookup must not expand the packed face table. Mesh
    // packets generally contain long consecutive runs of the same occurrence.
    const auto& faces=impl_->mesh.triangle_references;
    std::string_view previous_path;
    std::size_t last_slot=0;
    const auto lookup=[&](std::string_view path) {
        if(previous_path!=path){last_slot=state->slot(path);previous_path=path;}
        return last_slot;
    };
    for(std::size_t t=0;t<faces.size();++t) {
        const auto slot=lookup(faces[t].instance_path.get());
        state->triangles.push_back(slot);
        for(unsigned c=0;c<3;++c) {
            triangles.push_back(float(slot));
            state->source_bounds[slot].include(impl_->mesh.vertices[impl_->mesh.triangles[t*3+c]]);
            if(impl_->deformation&&(t<impl_->deformation->range.triangle||
                    t>=impl_->deformation->range.triangle+impl_->deformation->nominal.triangle_references.size()))
                state->stationary_source_bounds[slot].include(impl_->mesh.vertices[impl_->mesh.triangles[t*3+c]]);
        }
    }
    for(std::size_t i=0;i<impl_->line_ranges.size();++i) {
        const auto& edge=impl_->mesh.edges[impl_->line_mesh_edge_indices[i]];
        const auto slot=lookup(edge.reference.instance_path.get());
        lines.insert(lines.end(),impl_->line_ranges[i].second,float(slot));
        for(auto p:edge.points)state->source_bounds[slot].include(p);
        if(impl_->deformation&&(impl_->line_mesh_edge_indices[i]<impl_->deformation->range.edge||
                impl_->line_mesh_edge_indices[i]>=impl_->deformation->range.edge+impl_->deformation->nominal.edges.size()))
            for(auto p:edge.points)state->stationary_source_bounds[slot].include(p);
    }
    for(const auto& image:impl_->mesh.images) {
        auto& bounds=state->source_bounds[state->slot(image.reference.instance_path)];
        for(auto p:image.surface_vertices)bounds.include(p);
        if(impl_->deformation)for(auto p:image.surface_vertices)state->stationary_source_bounds[state->slot(image.reference.instance_path)].include(p);
    }
    // Unknown or invisible members do not silently create an inert handle.
    if(std::ranges::any_of(state->source_bounds.begin()+1,state->source_bounds.end(),[](const auto& b){return !b.valid;})) {
        doneCurrent();return false;
    }
    for(const auto& b:state->source_bounds)if(b.valid)for(auto p:b.corners())state->bounds.include(p);
    // Preserve normal-box pruning, splitting only at occurrence boundaries.
    for(std::size_t begin=0;begin<impl_->smooth_silhouette_triangles.size();) {
        const auto slot=state->triangles[impl_->smooth_silhouette_triangles[begin].source_triangle];
        auto end=begin+1;
        while(end<impl_->smooth_silhouette_triangles.size()&&state->triangles[impl_->smooth_silhouette_triangles[end].source_triangle]==slot)++end;
        auto blocks=smooth_silhouette_blocks(std::span(impl_->smooth_silhouette_triangles).subspan(begin,end-begin));
        for(auto& block:blocks){block.begin+=begin;block.end+=begin;}
        state->smooth_groups.push_back({slot,std::move(blocks)});begin=end;
    }
    for(const auto& pair:{std::pair{&state->triangle_slots,&triangles},std::pair{&state->line_slots,&lines}}) {
        pair.first->create();pair.first->bind();
        pair.first->allocate(pair.second->data(),int(pair.second->size()*sizeof(float)));pair.first->release();
    }
    state->texture=std::make_unique<QOpenGLTexture>(QOpenGLTexture::Target2D);
    state->texture->setFormat(QOpenGLTexture::RGBA32F);state->texture->setSize(4,int(state->poses.size()));
    state->texture->setMipLevels(1);state->texture->allocateStorage(QOpenGLTexture::RGBA,QOpenGLTexture::Float32);
    state->texture->setMinMagFilters(QOpenGLTexture::Nearest,QOpenGLTexture::Nearest);
    state->texture->setWrapMode(QOpenGLTexture::ClampToEdge);
    state->resume_selection=!impl_->suspended_selection_kinds.has_value();
    impl_->rigid_motion=std::move(state);upload_rigid_motion();doneCurrent();
    set_selection_suspended(true);impl_->relation_marks->labels.clear();impl_->relation_marks->update();
    impl_->silhouette_view_direction.reset();update();return true;
}

bool MeshView::set_rigid_motion_poses(std::span<const kernel::RigidTransform> poses) {
    auto* state=impl_->rigid_motion.get();if(!state||poses.size()+1!=state->poses.size())return false;
    if(std::ranges::any_of(poses,[](const auto& p){return !p.valid()||
        std::abs(p.translation.x)>std::numeric_limits<float>::max()/4.||
        std::abs(p.translation.y)>std::numeric_limits<float>::max()/4.||
        std::abs(p.translation.z)>std::numeric_limits<float>::max()/4.;}))return false;
    if(std::equal(poses.begin(),poses.end(),state->poses.begin()+1))return true;
    std::copy(poses.begin(),poses.end(),state->poses.begin()+1);
    state->bounds={};for(std::size_t i=0;i<state->poses.size();++i)if(state->source_bounds[i].valid)
        for(auto p:state->source_bounds[i].corners())state->bounds.include(state->poses[i].point(p));
    impl_->silhouette_view_direction.reset();update();return true;
}

void MeshView::end_rigid_motion() {
    if(!impl_->rigid_motion)return;
    finish_motion_control(true);
    impl_->motion_control={};impl_->motion_control_begin={};impl_->motion_control_move={};impl_->motion_control_finish={};
    const bool resume=impl_->rigid_motion->resume_selection;
    const bool own_context=context()&&QOpenGLContext::currentContext()!=context();
    if(own_context)makeCurrent();
    impl_->rigid_motion.reset();
    if(own_context)doneCurrent();
    impl_->silhouette_view_direction.reset();
    if(resume)set_selection_suspended(false);
    update();
}

void MeshView::upload_rigid_motion() {
    if(!impl_->rigid_motion)return;
    auto& state=*impl_->rigid_motion;state.texture->bind(1);
    const bool first=state.uploaded.empty();state.uploaded.resize(state.poses.size());
    std::size_t bytes{};
    for(std::size_t i=0;i<state.poses.size();++i) {
        const auto& p=state.poses[i];const auto& r=p.rotation;
        const std::array<float,16> matrix{float(r[0]),float(r[3]),float(r[6]),0,
            float(r[1]),float(r[4]),float(r[7]),0,float(r[2]),float(r[5]),float(r[8]),0,
            float(p.translation.x),float(p.translation.y),float(p.translation.z),1};
        if(first||matrix!=state.uploaded[i]) {
            glTexSubImage2D(GL_TEXTURE_2D,0,0,int(i),4,1,GL_RGBA,GL_FLOAT,matrix.data());
            state.uploaded[i]=matrix;bytes+=sizeof(matrix);
        }
    }
    glActiveTexture(GL_TEXTURE0);
    if(bytes) {
        setProperty("rigidMotionMatrixUploadCount",property("rigidMotionMatrixUploadCount").toULongLong()+1);
        setProperty("rigidMotionMatrixUploadBytes",property("rigidMotionMatrixUploadBytes").toULongLong()+bytes);
    }
}

void MeshView::paint_motion_control(QPainter& painter) const {
    if(impl_->rigid_motion)paint_transient_screen_icons(painter);
    // Only the mechanism's prepared presentation is meaningful in a moved
    // scene. Ordinary construction annotations remain suspended until exit.
    if(impl_->rigid_motion)for(const auto& edge:impl_->transient_edges) {
        if(!edge.reference.semantic_key.starts_with("mechanism-joint:")&&!edge.reference.semantic_key.starts_with("mechanism-link:"))continue;
        const auto color=edge.color=="#00D1FF"?QColor("#00D1FF"):
            palette().color(QPalette::Window).lightness()>128?QColor("#538A35"):QColor("#A2E88A");
        painter.setPen(QPen(color,1.5));
        for(std::size_t i=1;i<edge.points.size();++i) {
            const auto first=project_motion_control_point(edge.points[i-1]),second=project_motion_control_point(edge.points[i]);
            if(first&&second)painter.drawLine(*first,*second);
        }
    }
    if(impl_->motion_control)if(const auto control=impl_->motion_control()) {
        painter.setPen(QPen(control->purple_guides?QColor("#D05CFF"):
            palette().color(QPalette::Window).lightness()>128?QColor("#538A35"):QColor("#A2E88A"),1.5));
        if(control->show_lever)for(const auto& [a,b]:control->guides) {
            const auto first=project_motion_control_point(a),second=project_motion_control_point(b);
            if(first&&second)painter.drawLine(*first,*second);
        }
        if(control->show_lever)if(const auto point=project_motion_control_point(control->grip))
            draw_circular_marker(painter,*point,QColor(control->azure_grips?"#00D1FF":"#D05CFF"),6.0);
        if(control->show_lever&&!control->value_label.empty())if(const auto point=project_motion_control_point(control->grip)) {
            painter.setPen(palette().color(QPalette::WindowText));
            const auto text=QString::fromStdString(control->value_label);
            auto baseline=*point+QPointF(10,-10);
            if(control->guides.size()>1)if(const auto center=project_motion_control_point(control->guides.back().first))
                baseline=motion_label_baseline(*point,*center,QFontMetricsF(painter.font()).boundingRect(text));
            painter.drawText(baseline,text);
        }
        if(control->show_lever&&control->center_grip)if(const auto point=project_motion_control_point(*control->center_grip))
            draw_circular_marker(painter,*point,QColor("#00D1FF"),6.0);
        painter.setPen(QPen(QColor("#00A8CC"),1.2));
        for(const auto& [a,b]:control->orientation_guides) {
            const auto first=project_motion_control_point(a),second=project_motion_control_point(b);
            if(first&&second)painter.drawLine(*first,*second);
        }
        painter.setPen(QPen(QColor("#D05CFF"),1.5));
        for(const auto& [a,b]:control->joint_guides) {
            const auto first=project_motion_control_point(a),second=project_motion_control_point(b);
            if(first&&second)painter.drawLine(*first,*second);
        }
        for(const auto& node:control->nodes)if(const auto point=project_motion_control_point(node.point)) {
            if(!node.diamond)draw_circular_marker(painter,*point,QColor(node.purple?"#D05CFF":"#00D1FF"),6.0);
            else {
                painter.setPen(QPen(QColor("#164B59"),1.5));painter.setBrush(QColor("#00D1FF"));
                painter.drawPolygon(QPolygonF{*point+QPointF(0,-8),*point+QPointF(8,0),*point+QPointF(0,8),*point+QPointF(-8,0)});
            }
            if(!node.label.empty()) {
                painter.setPen(palette().color(QPalette::WindowText));
                painter.drawText(*point+QPointF(9,-9),QString::fromStdString(node.label));
            }
        }
    }
}
