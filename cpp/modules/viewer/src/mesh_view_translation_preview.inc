bool MeshView::translate_prepared_occurrence(const std::string& path,kernel::Vec3 delta,
        std::array<std::size_t,2> occurrence_vertex_count,std::array<std::size_t,2> following_vertices) {
    if(impl_->deformation)return false;
    end_rigid_motion();
    const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_DRAG");
    QElapsedTimer timer;if(profile)timer.start();
    const auto mark=[&](const char* phase) {
        if(profile){std::fprintf(stderr,"Rigid translation %s: %.3f ms\n",phase,timer.nsecsElapsed()/1e6);timer.restart();}
    };
    const auto rejected=[&](const char* reason) {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAG_SCENE_ORACLE"))
            std::fprintf(stderr,"Rigid translation fallback: %s\n",reason);
        return false;
    };
    if(path.empty()||!std::isfinite(delta.x)||!std::isfinite(delta.y)||!std::isfinite(delta.z)||
            !isValid()||impl_->gpu_dirty||retained_upload_borrowed_||
            !impl_->active_sketch_owner_id.empty()||impl_->editing_sketch_layer||
            impl_->command_references||
            impl_->surface_source_mesh||!impl_->mesh.images.empty()||
            !impl_->scalar_values.empty()||!impl_->result_displacements.empty())return rejected("viewer state");
    // Only disjoint branches can retain their native mate annotations.
    // A row on the moving branch or any ancestor may follow the placement.
    for(const auto& dimension:impl_->mesh.dimensions) {
        const std::string_view owner=dimension.reference.instance_path.get();
        if(!dimension.reference.semantic_key.starts_with("placement-reference:") ||
                owner.starts_with(path) || path.starts_with(owner))return rejected("moving dimension");
    }
    if(impl_->scene_annotation_layer) {
        const auto& layer=*impl_->scene_annotation_layer;const auto& m=impl_->mesh;const auto& r=m.original_references;
        if(layer.display.counts!=std::array<std::size_t,6>{m.edges.size(),m.points.size(),m.axes.size(),m.dimensions.size(),m.constraint_markers.size(),m.images.size()}||
                layer.references.prefix!=std::array<std::size_t,6>{r.vertices.size(),r.triangles.size(),r.triangle_references.size(),r.edges.size(),r.points.size(),r.axes.size()})
            return rejected("nonempty annotation suffix");
    }
    if(!pending_scene_key_.empty()&&pending_scene_revision_!=impl_->base_mesh_revision)
        return rejected("changed retained publication");
    const auto belongs=[&](const auto& value) {
        const std::string_view candidate=value;
        // Native paths concatenate length-prefixed occurrence IDs. A complete
        // occurrence path is therefore an unambiguous descendant prefix.
        return candidate.starts_with(path);
    };
    if(impl_->rigid_translation_preview&&(impl_->rigid_translation_preview->path!=path||
            impl_->rigid_translation_preview->vertex_count!=occurrence_vertex_count||
            impl_->rigid_translation_preview->following_vertices!=following_vertices))
        impl_->rigid_translation_preview.reset();
    if(!impl_->rigid_translation_preview) {
        std::vector<Impl::RigidTranslationPreview::TopologySeparation> topology_separations;
        // Shading separates exact face/occurrence identities. Silhouette
        // adjacency also uses owner keys, so mixed material is reusable only
        // when no moving/stationary owner can share that connectivity domain.
        // Repeated-source material and unreferenced moving faces keep the
        // ordinary path even when spatially separated at this instant.
        // A mutable lookup expands the packed face table for the entire assembly.
        const auto& faces=impl_->mesh.triangle_references;
        if(faces.empty()||
                faces.size()*3!=impl_->mesh.triangles.size())return rejected("material ownership");
        const bool whole=std::ranges::all_of(faces,
            [&](const auto& face){return belongs(face.instance_path.get());});
        if(!whole) {
            std::map<std::string,unsigned,std::less<>> owners;
            const auto register_owner=[&](std::string_view owner,bool moving) {
                const unsigned side=moving?1:2;
                auto found=owners.find(owner);
                if(found==owners.end())found=owners.emplace(owner,0).first;
                auto& sides=found->second;sides|=side;
                return sides!=3;
            };
            bool moving=false;
            const kernel::FaceReference* previous=nullptr;
            for(const auto& face:faces) {
                if(previous==&face)continue; // Same packed record, including the occurrence path.
                previous=&face;
                const bool moved=belongs(face.instance_path.get());moving|=moved;
                if(moved&&!face.valid())return rejected("unreferenced moving material");
                // Adjacency uses owner + '|' + semantic, then queries topology
                // under the prefix before its first '|'. Match that exact
                // connectivity domain, including composite stationary owners.
                // Unreferenced stationary faces occupy the empty domain and
                // never share shaded normals with referenced moving material.
                auto owner=face.valid()?std::string_view(face.owner_id):std::string_view{};
                owner=owner.substr(0,owner.find('|'));
                if(!register_owner(owner,moved))return rejected("shared material owner");
            }
            // Only topology edges queried by a material owner participate in
            // silhouette adjacency. Standalone datum/curve wires may use the
            // same owner vocabulary in several occurrences without connecting
            // their unrelated material faces.
            std::map<std::string,std::size_t,std::less<>> crossing_domains;
            for(const auto& edge:impl_->mesh.edges) {
                if(edge.overlay||edge.points.size()<2)continue;
                const auto domain=owners.find(edge.reference.owner_id);
                const bool moved=belongs(edge.reference.instance_path.get());
                if(domain==owners.end()||domain->second==(moved?1u:2u))continue;
                const auto [crossing,inserted]=crossing_domains.emplace(domain->first,topology_separations.size());
                if(inserted)topology_separations.emplace_back();
                auto& proof=topology_separations[crossing->second];
                for(std::size_t i=1;i<edge.points.size();++i) {
                    if(moved)proof.moving.emplace_back(edge.points[i-1],edge.points[i]);
                    else proof.stationary.insert(proof.key(edge.points[i-1],edge.points[i]));
                }
            }
            // A shared topology name alone is not a connection. In particular,
            // unnamed outline wires can coexist with unrelated unnamed faces.
            // Record every opposite-side triangle segment in those domains.
            // Reuse is allowed only with no exact rounded segment coincidence
            // in the initial frame AND in every proposed translated frame.
            // This also catches previously hidden candidates becoming exposed.
            for(std::size_t t=0;!crossing_domains.empty()&&t<faces.size();++t) {
                const auto& face=faces[t];
                auto owner=face.valid()?std::string_view(face.owner_id):std::string_view{};
                owner=owner.substr(0,owner.find('|'));
                const auto crossing=crossing_domains.find(owner);if(crossing==crossing_domains.end())continue;
                auto& proof=topology_separations[crossing->second];
                const bool moved=belongs(face.instance_path.get());
                for(unsigned side=0;side<3;++side) {
                    const auto a=impl_->mesh.triangles[t*3+side],b=impl_->mesh.triangles[t*3+(side+1)%3];
                    if(a>=impl_->mesh.vertices.size()||b>=impl_->mesh.vertices.size())return rejected("triangle vertex");
                    const auto& first=impl_->mesh.vertices[a];const auto& second=impl_->mesh.vertices[b];
                    if(moved)proof.moving.emplace_back(first,second);
                    else proof.stationary.insert(proof.key(first,second));
                }
            }
            for(const auto& proof:topology_separations)
                if(!proof.separated({}))return rejected("initial cross-occurrence topology segment");
            if(!moving)return rejected("missing material occurrence");
        }
        Impl::RigidTranslationPreview next;next.path=path;next.vertex_count=occurrence_vertex_count;next.following_vertices=following_vertices;
        next.topology_separations=std::move(topology_separations);
        next.serial=++impl_->rigid_translation_sequence;
        const auto append_range=[](auto& ranges,std::size_t first,std::size_t count) {
            if(!ranges.empty()&&ranges.back().first+ranges.back().second==first)ranges.back().second+=count;
            else ranges.emplace_back(first,count);
        };
        for(std::size_t i=0;i<faces.size();++i)
            if(belongs(faces[i].instance_path.get()))append_range(next.triangle_ranges,i*18,18);
        const auto remember=[&](kernel::Vec3& point){next.points.emplace_back(&point,point);};
        std::vector<unsigned char> owners;
        const auto collect=[&](auto& geometry,std::size_t owned_count=0,std::size_t suffix=0,bool reference_copy=false) {
            if(geometry.triangle_references.size()*3!=geometry.triangles.size())return rejected("triangle layout");
            if(suffix>geometry.vertices.size()||owned_count>geometry.vertices.size()-suffix)
                return rejected("vertex span size");
            const auto owned_end=geometry.vertices.size()-suffix;
            const auto owned_begin=owned_end-owned_count;
            if(reference_copy) {
                // prepare_reference_face_packet copies the entire original vertex
                // array, but filters faces. Keep the proven owners of that prefix,
                // including unused samples. Only scaled helpers are appended.
                if(geometry.vertices.size()!=owners.size()+4*impl_->scaled_reference_faces.size())
                    return rejected("reference vertex layout");
                owners.resize(geometry.vertices.size());
            } else owners.assign(geometry.vertices.size(),0);
            const auto& references=geometry.triangle_references;
            for(std::size_t t=0;t<references.size();++t) {
                const unsigned char owner=belongs(references[t].instance_path.get())?1:2;
                for(unsigned c=0;c<3;++c) {
                    const auto vertex=geometry.triangles[t*3+c];
                    if(vertex>=owners.size())return rejected("triangle vertex");
                    owners[vertex]|=owner;
                    if(owners[vertex]==3)return rejected("shared vertex");
                }
            }
            for(std::size_t i=0;i<owners.size();++i) {
                if(i>=owned_begin&&i<owned_end) {
                    if(owners[i]==2)return rejected("vertex span ownership");
                    owners[i]=1;
                    remember(geometry.vertices[i]);
                } else if(owners[i]==1) {
                    if(owned_count)return rejected("moving vertex outside span");
                    remember(geometry.vertices[i]);
                }
                else if(owners[i]==0) {
                    if(!owned_count)return rejected("unknown unused vertex");
                    owners[i]=2;
                }
            }
            for(auto& edge:geometry.edges)if(belongs(edge.reference.instance_path.get())) {
                // Annotation geometry has its own coordinate vocabulary.
                if(edge.annotation)return rejected("edge annotation");
                for(auto& point:edge.points)remember(point);
                if(edge.exact_spline)for(auto& point:edge.exact_spline->poles)remember(point);
            }
            for(auto& point:geometry.points)if(belongs(point.reference.instance_path.get()))remember(point.position);
            for(auto& axis:geometry.axes)if(belongs(axis.reference.instance_path.get()))remember(axis.point);
            return true;
        };
        if(!collect(impl_->mesh,occurrence_vertex_count[0],following_vertices[0])||
                !collect(impl_->mesh.original_references,occurrence_vertex_count[1],following_vertices[1])||
                !collect(impl_->persisted_reference_mesh,0,0,true)||!collect(impl_->sheet_container_pick_mesh))return false;
        for(auto& marker:impl_->mesh.constraint_markers)
            if(belongs(marker.reference.instance_path.get()))remember(marker.position);
        for(auto& [key,frame]:impl_->mesh.annotation_frames)if(belongs(key.second))remember(frame.origin);
        for(auto& [key,frame]:impl_->object_bounds)if(belongs(key.second))remember(frame.origin);
        if(impl_->scene_annotation_layer)
            for(auto& [key,frame]:impl_->scene_annotation_layer->display.object_bounds)if(belongs(key.second))remember(frame.origin);
        for(auto& helper:impl_->scaled_reference_edges)
            if(helper.source_edge<impl_->mesh.edges.size()&&
                    belongs(impl_->mesh.edges[helper.source_edge].reference.instance_path.get()))remember(helper.center);
        for(auto& helper:impl_->scaled_reference_faces)
            if(helper.source_edge<impl_->mesh.edges.size()&&
                    belongs(impl_->mesh.edges[helper.source_edge].reference.instance_path.get()))remember(helper.center);
        for(const auto& candidate:impl_->silhouette_candidates)
            next.silhouette_points.emplace_back(candidate.first,candidate.second);
        for(std::size_t i=0;i<impl_->line_mesh_edge_indices.size();++i)
            if(belongs(impl_->mesh.edges[impl_->line_mesh_edge_indices[i]].reference.instance_path.get())) {
                next.moving_lines.push_back(i);
                append_range(next.line_ranges,std::size_t(impl_->line_ranges[i].first)*6,
                    std::size_t(impl_->line_ranges[i].second)*6);
            }
        // Only the moving ranges need their original normals and wire colors.
        // Store them consecutively in the same order used for each upload.
        const auto read_ranges=[](auto& buffer,const auto& ranges,auto& values) {
            if(ranges.empty())return true;
            if(!buffer.bind())return false;
            std::size_t total=0;
            for(const auto& range:ranges)total+=range.second;
            values.resize(total);
            std::size_t offset=0;
            for(const auto& [first,count]:ranges) {
                if(!buffer.read(static_cast<int>(first*sizeof(float)),values.data()+offset,
                        static_cast<int>(count*sizeof(float))))return false;
                offset+=count;
            }
            return true;
        };
        makeCurrent();
        const bool read=read_ranges(impl_->vertices,next.triangle_ranges,next.triangles)&&
            read_ranges(impl_->lines,next.line_ranges,next.lines);
        doneCurrent();
        if(!read)return rejected("buffer read");
        impl_->rigid_translation_preview=std::move(next);
    }
    mark("prepare");
    auto& preview=*impl_->rigid_translation_preview;
    const kernel::Vec3 displacement{preview.displacement.x+delta.x,
        preview.displacement.y+delta.y,preview.displacement.z+delta.z};
    for(const auto& proof:preview.topology_separations)
        if(!proof.separated(displacement))return rejected("translated cross-occurrence topology segment");
    if(!pending_scene_key_.empty()) {
        // The prepared record already owns every changed coordinate's original
        // double value. Retain the requested absolute displacement, not a second
        // complete CPU scene and GL upload. Any replacement/invalidation of the
        // prepared record makes this token unavailable to ordinary restoration.
        auto saved=std::move(pending_scene_);
        saved->retained_translation_serial=impl_->rigid_translation_preview->serial;
        saved->retained_translation_displacement=impl_->rigid_translation_preview->displacement;
        saved->offer_original_faces=impl_->offer_original_faces;
        saved->offer_original_containers=impl_->offer_original_containers;
        retire_scene(std::move(retained_scene_));retained_scene_=std::move(saved);
        retained_scene_key_=std::move(pending_scene_key_);pending_scene_key_.clear();pending_scene_.reset();
    }
    mark("retain");
    apply_prepared_occurrence_translation(displacement);
    return true;
}

void MeshView::apply_prepared_occurrence_translation(kernel::Vec3 displacement) {
    const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_DRAG");
    QElapsedTimer timer;if(profile)timer.start();
    const auto mark=[&](const char* phase) {
        if(profile){std::fprintf(stderr,"Rigid translation %s: %.3f ms\n",phase,timer.nsecsElapsed()/1e6);timer.restart();}
    };
    auto& preview=*impl_->rigid_translation_preview;
    preview.displacement=displacement;
    const auto belongs=[&](const auto& value){return std::string_view(value).starts_with(preview.path);};
    const auto shift=[&](kernel::Vec3 point) {
        if(displacement.x==0&&displacement.y==0&&displacement.z==0)return point;
        return kernel::Vec3{point.x+preview.displacement.x,point.y+preview.displacement.y,point.z+preview.displacement.z};
    };
    for(auto& [point,initial]:preview.points)*point=shift(initial);
    // Screen-sized helpers are derived from the exact current source and the
    // current camera scale. Their stored initial coordinates may predate a zoom;
    // recompute only these small tails instead of invalidating the rigid scene.
    impl_->rescale_reference_helpers(true);
    // Reuse only normals. Positions are converted from the current double
    // coordinates exactly as in the ordinary upload, not incremented in float.
    std::size_t offset=0;
    for(const auto& [first,count]:preview.triangle_ranges)for(std::size_t i=first/6;i<(first+count)/6;++i) {
        const auto& point=impl_->mesh.vertices[impl_->mesh.triangles[i]];
        preview.triangles[offset]=float(point.x);preview.triangles[offset+1]=float(point.y);preview.triangles[offset+2]=float(point.z);offset+=6;
    }
    offset=0;
    for(const auto index:preview.moving_lines) {
        const auto& edge=impl_->mesh.edges[impl_->line_mesh_edge_indices[index]];
        for(std::size_t i=1;i<edge.points.size();++i)for(const auto& point:{edge.points[i-1],edge.points[i]}) {
            preview.lines[offset]=float(point.x);preview.lines[offset+1]=float(point.y);preview.lines[offset+2]=float(point.z);offset+=6;
        }
    }
    const auto& faces=impl_->mesh.triangle_references;
    for(auto& triangle:impl_->smooth_silhouette_triangles) {
        if(!belongs(faces[triangle.source_triangle].instance_path.get()))continue;
        for(unsigned c=0;c<3;++c) {
            const auto& point=impl_->mesh.vertices[impl_->mesh.triangles[triangle.source_triangle*3+c]];
            triangle.points[c]={float(point.x),float(point.y),float(point.z)};
        }
    }
    for(std::size_t i=0;i<impl_->silhouette_candidates.size();++i) {
        if(!belongs(faces[impl_->silhouette_candidates[i].source_triangle].instance_path.get()))continue;
        const auto convert=[&](QVector3D point) {
            const auto next=shift({point.x(),point.y(),point.z()});return QVector3D(float(next.x),float(next.y),float(next.z));
        };
        impl_->silhouette_candidates[i].first=convert(preview.silhouette_points[i].first);
        impl_->silhouette_candidates[i].second=convert(preview.silhouette_points[i].second);
    }
    mark("coordinates");
    const auto write_ranges=[](auto& buffer,const auto& ranges,const auto& values) {
        buffer.bind();
        std::size_t start=0;
        for(const auto& [first,count]:ranges) {
            buffer.write(static_cast<int>(first*sizeof(float)),values.data()+start,static_cast<int>(count*sizeof(float)));
            start+=count;
        }
    };
    makeCurrent();
    write_ranges(impl_->vertices,preview.triangle_ranges,preview.triangles);
    write_ranges(impl_->lines,preview.line_ranges,preview.lines);
    doneCurrent();
    mark("buffers");
    impl_->silhouette_view_direction.reset();impl_->silhouette_color_key.reset();
    impl_->selected_source_key.reset();impl_->face_boundaries.clear();
    impl_->display_picking_index.reset();impl_->reference_picking_index.reset();
    impl_->sheet_container_picking_index.reset();impl_->picking_metadata.reset();
    impl_->candidates.clear();impl_->has_candidates_position=false;
    impl_->reference_faces_dirty=true;
    impl_->dimension_bounds=kernel::model_envelope(impl_->mesh);
    if(impl_->scene_annotation_layer) {
        impl_->scene_annotation_layer->display.base_index.reset();
        impl_->scene_annotation_layer->display.bounds=impl_->dimension_bounds;
    }
    ++impl_->base_mesh_revision;++impl_->picker_overlay_revision;
    preview.publication=impl_->base_mesh_revision;
    setProperty("rigidTranslationUploadCount",property("rigidTranslationUploadCount").toULongLong()+1);
    std::size_t uploaded=0;
    for(const auto& range:preview.triangle_ranges)uploaded+=range.second;
    for(const auto& range:preview.line_ranges)uploaded+=range.second;
    setProperty("rigidTranslationFloatCount",QVariant::fromValue<qulonglong>(uploaded));
    mark("indices and bounds");
    update();
}
