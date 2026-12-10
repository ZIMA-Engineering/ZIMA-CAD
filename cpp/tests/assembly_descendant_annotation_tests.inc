void same_references(const kernel::ViewerReferenceGeometry& a,const kernel::ViewerReferenceGeometry& b) {
        require(a.triangle_references.size()==b.triangle_references.size()&&a.edges.size()==b.edges.size()&&
            a.points.size()==b.points.size()&&a.axes.size()==b.axes.size(),"Nested annotation reference count differs from native scene");
        const auto key=[](const auto& ref){return std::tuple{ref.instance_path,ref.owner_id,ref.semantic_key};};
        using Key=std::tuple<std::string,std::string,std::string>;
        const auto faces=[&](const auto& r) {
            std::map<Key,std::vector<std::array<double,9>>> result;
            for(std::size_t i=0;i<r.triangle_references.size();++i) {
                std::array<double,9> vertices{};
                for(std::size_t j=0;j<3;++j) {const auto v=r.vertices.at(r.triangles.at(3*i+j));vertices[3*j]=v.x;vertices[3*j+1]=v.y;vertices[3*j+2]=v.z;}
                result[key(r.triangle_references[i])].push_back(vertices);
            }
            for(auto& [id,triangles]:result)std::ranges::sort(triangles);
            return result;
        };
        require(faces(a)==faces(b),"Nested reference triangles changed exact per-level coordinates/identity");
        for(const auto& edge:a.edges) {
            const auto found=std::ranges::find_if(b.edges,[&](const auto& other){return key(other.reference)==key(edge.reference);});
            require(found!=b.edges.end()&&found->points==edge.points&&found->exact_spline==edge.exact_spline,"Nested exact edge coordinates changed");
        }
        for(const auto& point:a.points) {
            const auto found=std::ranges::find_if(b.points,[&](const auto& other){return key(other.reference)==key(point.reference);});
            require(found!=b.points.end()&&found->position==point.position,"Nested point coordinates changed");
        }
        for(const auto& axis:a.axes) {
            const auto found=std::ranges::find_if(b.axes,[&](const auto& other){return key(other.reference)==key(axis.reference);});
            require(found!=b.axes.end()&&found->point==axis.point&&found->direction==axis.direction&&found->display_length==axis.display_length,"Nested Axis frame changed");
        }
}

// Native-reference oracle for a repeated, rotated three-level source chain.
void verify_descendant_annotations() {
    double maximum_frame_bound_delta{};
    auto part=document::PartDocument::create_default();
    if(part.body_history.bodies().empty())static_cast<void>(part.body_history.create_body("Material"));
    auto imported=document::PartDocument::create_imported_step_container("annotation-test.step");
    part.history.push_back(imported);part.insert_history_entry(document::PartHistoryKind::Feature,imported.id);
    kernel::BodyResult material;
    material.mesh.vertices={{0,0,0},{10,0,0},{0,10,0}};material.mesh.triangles={0,1,2};
    auto plane=std::make_shared<kernel::SurfaceGeometry>();
    material.mesh.triangle_references={{imported.id,"native-face",{},plane}};
    material.mesh.original_references.vertices=material.mesh.vertices;
    material.mesh.original_references.triangles=material.mesh.triangles;
    material.mesh.original_references.triangle_references=material.mesh.triangle_references;
    material.source_fingerprint="immutable material fixture";
    kernel::BodyResult calculated=material;
    calculated.body_outputs.emplace(part.body_history.active_body_id(),kernel::BodySnapshot{material});
    workspace::Workspace live;live.add_part(part,{calculated});
    auto leaf=assembly::AssemblyDocument::create_default();
    auto item=assembly::AssemblyDocument::create_part_occurrence("Part",part.document_id,{},document::component_source(part,{calculated}));
    item.placement={17,23,-9,21,-32,41};leaf.components.push_back(item);leaf.synchronize_history();live.add_assembly(leaf);
    auto middle=assembly::AssemblyDocument::create_default();
    auto group=assembly::AssemblyDocument::create_assembly_occurrence("Leaf",leaf.document_id,{},leaf);
    group.placement={31,-19,7,28,11,-37};middle.components.push_back(group);middle.synchronize_history();live.add_assembly(middle);
    auto top=assembly::AssemblyDocument::create_default();
    auto branch=assembly::AssemblyDocument::create_assembly_occurrence("Middle",middle.document_id,{},middle);
    branch.placement={-53,21,17,-23,41,15};top.components.push_back(branch);
    branch.occurrence_id="second-annotation-branch";branch.placement={93,-27,33,19,-14,57};top.components.push_back(branch);
    top.synchronize_history();live.add_assembly(top);live.activate(top.document_id);live.display_top_level(top.document_id);
    auto* root=live.open_assembly(top.document_id);
    viewer::MeshView view;view.set_mesh(top.build_scene());
    view.setProperty("assemblyReferenceSceneDocument",QString::fromStdString(top.document_id));
    view.setProperty("assemblyReferenceSceneGeneration",QVariant::fromValue<qulonglong>(root->session.data_generation()));
    view.setProperty("assemblyReferenceScenePublication",QVariant::fromValue<qulonglong>(view.base_mesh_revision()));
    static_cast<void>(app::prepared_assembly_reference_geometry(live,view,top.document_id));
    app::mark_assembly_annotation_material(live,view);
    const auto part_path=assembly::InstancePath{}.child(top.components.front().occurrence_id)
        .child(middle.components.front().occurrence_id).child(item.occurrence_id);
    require(app::descendant_annotations_are_separate(view,part_path),"Empty native Part annotation baseline was not separate");
    require(app::current_assembly_annotation_material(live,view),"Nested initial material proof rejected");
    require(view.set_scene_annotation_mesh({})&&app::prepare_assembly_annotation_references(live,view),"Nested empty layer rejected");
    const auto publication=view.base_mesh_revision();
    const auto cached=view.property("assemblyAnnotationScene").value<std::shared_ptr<const app::AssemblyAnnotationScene>>();
    const auto update_sources=[&] {
        auto next_leaf=live.open_assembly(leaf.document_id)->session.document();
        next_leaf.components.front().calculated_source=document::component_source(live.open_part(part.document_id)->session.document(),{calculated});
        live.open_assembly(leaf.document_id)->session.update_source_geometry(next_leaf);
        auto next_middle=live.open_assembly(middle.document_id)->session.document();
        auto source=assembly::AssemblyDocument::create_assembly_occurrence("Leaf",leaf.document_id,{},next_leaf,{},true);
        next_middle.components.front().calculated_source=source.calculated_source;
        next_middle.components.front().nested_snapshot=source.nested_snapshot;
        live.open_assembly(middle.document_id)->session.update_source_geometry(next_middle);
        auto next_top=root->session.document();
        source=assembly::AssemblyDocument::create_assembly_occurrence("Middle",middle.document_id,{},next_middle,{},true);
        for(auto& child:next_top.components) {child.calculated_source=source.calculated_source;child.nested_snapshot=source.nested_snapshot;}
        root->session.update_source_geometry(next_top);
    };
    const auto verify=[&] {
        verify_part_annotation_extraction(live.open_part(part.document_id)->session.document(),
            live.open_assembly(leaf.document_id)->session.document().components.front().calculated_source);
        require(app::current_assembly_annotation_material(live,view),"Annotation edit rejected proven unchanged descendant material");
        app::DescendantAnnotationPass extraction;
        auto delta=app::descendant_annotation_delta(live,cached->descendants,root->session.document(),{},extraction);
        const bool has_sketch=!live.open_part(part.document_id)->session.document().sketches.empty();
        require(extraction.parts.size()==(has_sketch?1u:0u)&&extraction.reused==(has_sketch?1u:0u),
            "Repeated rotated occurrences extracted their shared Part annotations more than once");
        auto native=root->session.document().build_scene();
        auto reference=view.mesh().original_references;
        app::truncate_annotation_references(reference,*cached->material_reference_counts);
        // The View owns synthetic midpoint candidates; the native scene does
        // not. Compare native packets before adding that picking-only tail.
        std::erase_if(reference.points,[](const auto& point){return point.reference.semantic_key.starts_with(kernel::edge_midpoint_prefix);});
        kernel::ViewerMesh complete;complete.original_references=std::move(reference);
        document::append_component_mesh(complete,delta);
        same_references(complete.original_references,native.original_references);
        require(view.set_scene_annotation_mesh(std::move(delta)),"Nested annotation View layer rejected");
        require(app::prepare_assembly_annotation_references(live,view),"Nested exact-reference cache update failed");
        require(view.base_mesh_revision()==publication,"Nested annotations republished material");
        using Snapshot=std::shared_ptr<const app::AssemblyReferenceSnapshot>;
        const auto prepared=view.property("preparedAssemblyReferences").value<Snapshot>();
        const auto expected=assembly::scene_reference_geometry(root->session.document(),view.mesh().original_references);
        same_references(prepared->prepared->geometry,expected);
        for(std::size_t i=0;i<expected.triangle_references.size();++i) {
            const auto& a=prepared->prepared->geometry.triangle_references[i].surface;
            const auto& b=expected.triangle_references[i].surface;
            require(bool(a)==bool(b)&&(!a||*a==*b),"Nested exact supporting surface frame changed");
        }
        for(const auto& packet:*prepared->prepared->nested) {
            const auto& source=live.open_assembly(packet.document_id)->session.document();
            same_references(packet.references(),assembly::scene_reference_geometry(source,source.build_scene().original_references));
        }
    };
    auto sketch=sketcher::Sketch::create_default();auto owner=document::PartDocument::create_sketch_container();
    sketch.owner_container_id=owner.id;static_cast<void>(sketch.add_segment(300,400,700,1100));
    auto changed=part;workspace::insert_new_sketch(changed,sketch,owner);changed.resolve_constructions();
    live.open_part(part.document_id)->session.commit(changed,{calculated});update_sources();verify();
    require(live.open_part(part.document_id)->session.undo(),"Nested Sketch Undo failed");update_sources();verify();
    require(live.open_part(part.document_id)->session.redo(),"Nested Sketch Redo failed");update_sources();verify();
    {
        auto native=root->session.document().build_scene();
        require(std::ranges::any_of(native.edges,[&](const auto& edge){return edge.reference.owner_id==sketch.id;}),
            "Preexisting Part Sketch fixture has no native display wire");
        viewer::MeshView loaded;loaded.set_mesh(std::move(native));
        app::mark_assembly_annotation_material(live,loaded);
        require(!app::descendant_annotations_are_separate(loaded,part_path),
            "Preexisting native Part Sketch wires may not be replaced by an appended-only layer");
        require(app::descendant_annotations_are_separate(view,part_path),
            "A new publication changed the original immutable annotation baseline");
    }
    auto assembly_sketch=sketcher::Sketch::create_default();auto assembly_owner=document::PartDocument::create_sketch_container();
    assembly_sketch.owner_container_id=assembly_owner.id;static_cast<void>(assembly_sketch.add_segment(-123,49,310,-27));
    auto changed_leaf=live.open_assembly(leaf.document_id)->session.document();changed_leaf.insert_sketch(assembly_sketch,assembly_owner);
    auto datum=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);datum.origin={17,-23,41};
    changed_leaf.constructions.push_back(datum);
    auto point_profile=sketcher::Sketch::create_default();
    auto point_feature=document::PartDocument::create_feature_container(point_profile.id);
    point_feature.feature.type=document::FeatureType::Point;point_profile.owner_container_id=point_feature.id;
    point_feature.combine_mode=document::CombineMode::Subtract;
    point_feature.placement.x=37;point_feature.origin_point_visible=true;
    changed_leaf.cuts.push_back({point_feature,{}});changed_leaf.sketches.push_back(point_profile);changed_leaf.synchronize_history();
    changed_leaf.resolve_constructions();live.open_assembly(leaf.document_id)->session.commit(changed_leaf);update_sources();verify();
    auto assembly_path=part_path;assembly_path.occurrence_ids.pop_back();
    require(app::activation_uses_published_material(live,assembly_path,true),
        "Assembly Sketch and Point incorrectly required material replacement");
    require(!app::activation_uses_published_material(live,assembly_path),
        "Assembly datums may not bypass their annotation publication");
    {
        auto unsupported=changed_leaf;
        unsupported.constructions.push_back(assembly::AssemblyDocument::create_construction(document::ConstructionKind::Plane));
        unsupported.synchronize_history();live.open_assembly(leaf.document_id)->session.commit(unsupported);
        require(!app::activation_uses_published_material(live,assembly_path,true),
            "An unsupported Plane presentation bypassed ordinary publication");
        require(live.open_assembly(leaf.document_id)->session.undo(),"Assembly activation eligibility Undo failed");
        auto material_feature=changed_leaf;material_feature.cuts.back().definition.feature.type=document::FeatureType::Modeling;
        live.open_assembly(leaf.document_id)->session.commit(material_feature);
        require(!app::activation_uses_published_material(live,assembly_path,true),
            "A material Feature was accepted as an annotation-only Point");
        require(live.open_assembly(leaf.document_id)->session.undo(),"Point classification Undo failed");
        auto rollback=changed_leaf;rollback.history_cursor=0;live.open_assembly(leaf.document_id)->session.commit(rollback);
        require(!app::activation_uses_published_material(live,assembly_path,true),
            "Assembly rollback reused full-history material");
        require(live.open_assembly(leaf.document_id)->session.undo(),"Assembly rollback eligibility Undo failed");
    }
    {
        auto nodes=app::capture_descendant_annotation_sources(live,root->session.document(),{},true);
        auto annotations=app::descendant_annotation_delta(live,nodes,root->session.document(),{});
        auto native=root->session.document().build_scene();auto material=native;
        app::remove_assembly_annotations(material,annotations);
        require(material.vertices==native.vertices&&material.triangles==native.triangles&&
            material.triangle_references==native.triangle_references,"Separating existing Sketch wires changed material");
        viewer::MeshView separated;separated.set_mesh(std::move(material));
        separated.setProperty("assemblyReferenceSceneDocument",QString::fromStdString(top.document_id));
        separated.setProperty("assemblyReferenceSceneGeneration",QVariant::fromValue<qulonglong>(root->session.data_generation()));
        separated.setProperty("assemblyReferenceScenePublication",QVariant::fromValue<qulonglong>(separated.base_mesh_revision()));
        static_cast<void>(app::prepared_assembly_reference_geometry(live,separated,top.document_id));
        app::mark_assembly_annotation_material(live,separated,std::move(nodes));
        require(app::descendant_annotations_are_separate(separated,part_path),"Existing Sketch wire separation was not recorded");
        const auto initial=separated.property("assemblyAnnotationScene").value<std::shared_ptr<const app::AssemblyAnnotationScene>>();
        const auto check_separated=[&] {
            require(app::current_assembly_annotation_material(live,separated),"Editing an existing Sketch lost proven material reuse");
            auto layer=app::descendant_annotation_delta(live,initial->descendants,root->session.document(),{});
            const auto authored_frames=layer.annotation_frames;
            require(separated.set_scene_annotation_mesh(std::move(layer))&&app::prepare_assembly_annotation_references(live,separated),
                "Existing Sketch annotation/reference update failed");
            const auto prepared=separated.property("preparedAssemblyReferences").value<std::shared_ptr<const app::AssemblyReferenceSnapshot>>();
            auto actual=prepared->prepared->geometry;
            std::erase_if(actual.points,[](const auto& p){return p.reference.semantic_key.starts_with(kernel::edge_midpoint_prefix);});
            const auto native=root->session.document().build_scene();
            for(const auto& [key,frame]:authored_frames) {
                require(native.annotation_frames.contains(key),"Nested annotation frame lost its native identity");
                const auto& expected=native.annotation_frames.at(key);
                const auto& actual_frame=separated.mesh().annotation_frames.at(key);
                require(actual_frame.origin==expected.origin&&actual_frame.axes==expected.axes&&actual_frame.valid==expected.valid,
                    "Nested annotation frame changed its authored position or orientation");
                // Full scene bounds visit the transformed points at every
                // ancestor; a small layer visits only its annotation points.
                // Their source coordinates above remain exactly identical.
                for(const auto pair:{std::pair{actual_frame.minimum,expected.minimum},std::pair{actual_frame.maximum,expected.maximum}})
                    maximum_frame_bound_delta=std::max({maximum_frame_bound_delta,std::abs(pair.first.x-pair.second.x),
                        std::abs(pair.first.y-pair.second.y),std::abs(pair.first.z-pair.second.z)});
                require(maximum_frame_bound_delta<=1e-8,"Nested annotation bounds exceed the 1e-8 mm scene tolerance");
            }
            same_references(actual,assembly::scene_reference_geometry(root->session.document(),native.original_references));
            for(const auto& packet:*prepared->prepared->nested) {
                const auto& source=live.open_assembly(packet.document_id)->session.document();
                same_references(packet.references(),assembly::scene_reference_geometry(source,source.build_scene().original_references));
            }
            const auto count=[&](const auto& mesh) {
                return std::ranges::count_if(mesh.edges,[&](const auto& edge) {
                    return edge.reference.owner_id==sketch.id&&edge.reference.instance_path==part_path.encoded();
                });
            };
            require(count(separated.mesh())==count(native),"Existing Sketch separation duplicated or dropped displayed wires");
            require(separated.base_mesh_revision()==initial->publication,"Existing Sketch edit republished material");
            viewer::MeshView full;full.set_mesh(native);
            const auto reference_mesh=[](const auto& source) {
                kernel::ViewerMesh mesh;const auto& r=source.original_references;
                mesh.vertices=r.vertices;mesh.triangles=r.triangles;mesh.triangle_references=r.triangle_references;
                mesh.edges=r.edges;mesh.points=r.points;mesh.axes=r.axes;return mesh;
            };
            const auto expected_references=reference_mesh(full.mesh()),actual_references=reference_mesh(separated.mesh());
            const auto semantic=[](const auto& candidates) {
                using Key=std::tuple<viewer::CandidateKind,double,std::string,std::string,std::string,viewer::CandidateGeometry,bool>;
                std::vector<Key> result;
                for(const auto& item:candidates)result.emplace_back(item.kind,item.distance,item.owner_id,item.semantic_key,
                    item.instance_path,item.geometry,item.marker_derived);
                return result;
            };
            for(const auto& edge:native.edges)if(edge.reference.owner_id==sketch.id&&edge.points.size()>1) {
                const auto a=edge.points.front(),b=edge.points.back();
                for(double side:{-1.,1.}) {
                    const kernel::Vec3 origin{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5+100.*side},direction{0,0,-side};
                    const auto expected=viewer::ordered_viewer_candidates(full.mesh(),expected_references,origin,direction,.01,true,true,true);
                    require(std::ranges::any_of(expected,[&](const auto& candidate) {
                        return candidate.instance_path==edge.reference.instance_path&&
                            (candidate.owner_id==sketch.id||candidate.owner_id==sketch.owner_container_id);
                    }),"Existing Sketch candidate oracle missed its authored wire");
                    require(semantic(viewer::ordered_viewer_candidates(separated.mesh(),actual_references,origin,direction,.01,true,true,true))==
                        semantic(expected),
                        "Separating existing Sketch annotations changed exact candidate identity, distance or order");
                }
            }
        };
        check_separated();
        auto edit=live.open_part(part.document_id)->session.document();
        static_cast<void>(edit.sketches.front().add_segment(-73,21,143,-27));edit.resolve_constructions();
        live.open_part(part.document_id)->session.commit(edit,{calculated});update_sources();check_separated();
        require(live.open_part(part.document_id)->session.undo(),"Existing Sketch Undo failed");update_sources();check_separated();
        require(live.open_part(part.document_id)->session.redo(),"Existing Sketch Redo failed");update_sources();check_separated();
        {
            // Repeat ordinary publication after both Part and nested Assembly
            // annotations have been edited. Reuse must survive separation and
            // reattachment without duplicating markers or mutating old readers.
            using Snapshot=std::shared_ptr<const app::AssemblyReferenceSnapshot>;
            const auto previous=separated.property("preparedAssemblyReferences").value<Snapshot>();
            std::vector<nlohmann::json> retained;
            for(const auto& packet:*previous->prepared->nested)
                retained.push_back(document::serialize_viewer_reference_geometry(packet.references()));
            auto nodes=app::capture_descendant_annotation_sources(live,root->session.document(),{},true);
            auto annotations=app::descendant_annotation_delta(live,nodes,root->session.document(),{});
            auto native=root->session.document().build_scene();auto material=native;
            app::remove_assembly_annotations(material,annotations);
            viewer::MeshView republished;republished.set_mesh(std::move(material));
            republished.setProperty("assemblyReferenceSceneDocument",QString::fromStdString(top.document_id));
            republished.setProperty("assemblyReferenceSceneGeneration",QVariant::fromValue<qulonglong>(root->session.data_generation()));
            republished.setProperty("assemblyReferenceScenePublication",QVariant::fromValue<qulonglong>(republished.base_mesh_revision()));
            static_cast<void>(app::prepared_assembly_reference_geometry(live,republished,top.document_id,previous));
            require(republished.property("preparedAssemblyReferences").value<Snapshot>()->prepared->nested==previous->prepared->nested,
                "Republishing unchanged annotated sources discarded prepared nested data");
            app::mark_assembly_annotation_material(live,republished,std::move(nodes));
            require(republished.set_scene_annotation_mesh(std::move(annotations))&&app::prepare_assembly_annotation_references(live,republished),
                "Republished annotation reference layer failed");
            const auto current=republished.property("preparedAssemblyReferences").value<Snapshot>();
            require(current->prepared->nested==previous->prepared->nested&&
                republished.property("assemblyNestedAnnotationReuseCount").toULongLong()==1,
                "Republishing unchanged annotated sources copied their already separated reference packets");
            auto actual=current->prepared->geometry;
            std::erase_if(actual.points,[](const auto& p){return p.reference.semantic_key.starts_with(kernel::edge_midpoint_prefix);});
            same_references(actual,assembly::scene_reference_geometry(root->session.document(),native.original_references));
            for(std::size_t i=0;i<current->prepared->nested->size();++i) {
                const auto& packet=(*current->prepared->nested)[i];
                const auto& source=live.open_assembly(packet.document_id)->session.document();
                same_references(packet.references(),assembly::scene_reference_geometry(source,source.build_scene().original_references));
                require(document::serialize_viewer_reference_geometry((*previous->prepared->nested)[i].references())==retained[i],
                    "Republished annotation separation mutated a retained reader");
            }
            const auto reused=republished.property("assemblyAnnotationScene").value<std::shared_ptr<const app::AssemblyAnnotationScene>>();
            const auto verify_edit_after_reuse=[&] {
                require(app::current_assembly_annotation_material(live,republished),"Annotation edit after republishing lost material proof");
                auto delta=app::descendant_annotation_delta(live,reused->descendants,root->session.document(),{});
                require(republished.set_scene_annotation_mesh(std::move(delta))&&app::prepare_assembly_annotation_references(live,republished),
                    "Annotation edit after republishing failed to update exact references");
                const auto edited=republished.property("preparedAssemblyReferences").value<Snapshot>();
                require(edited->prepared->geometry.triangle_references.indexed(),
                    "Annotation edit expanded packed root material references");
                auto root_refs=edited->prepared->geometry;
                std::erase_if(root_refs.points,[](const auto& p){return p.reference.semantic_key.starts_with(kernel::edge_midpoint_prefix);});
                same_references(root_refs,assembly::scene_reference_geometry(root->session.document(),root->session.document().build_scene().original_references));
                for(std::size_t i=0;i<edited->prepared->nested->size();++i) {
                    const auto& packet=(*edited->prepared->nested)[i];
                    require(packet.references().triangle_references.indexed(),
                        "Annotation edit expanded packed nested material references");
                    const auto& source=live.open_assembly(packet.document_id)->session.document();
                    same_references(packet.references(),assembly::scene_reference_geometry(source,source.build_scene().original_references));
                    require(document::serialize_viewer_reference_geometry((*previous->prepared->nested)[i].references())==retained[i],
                        "Later annotation edits mutated an earlier shared reference reader");
                }
            };
            auto further=live.open_part(part.document_id)->session.document();
            static_cast<void>(further.sketches.front().add_segment(19,-57,113,91));further.resolve_constructions();
            live.open_part(part.document_id)->session.commit(further,{calculated});update_sources();verify_edit_after_reuse();
            require(live.open_part(part.document_id)->session.undo(),"Annotation edit after reuse Undo failed");update_sources();verify_edit_after_reuse();
            require(live.open_part(part.document_id)->session.redo(),"Annotation edit after reuse Redo failed");update_sources();verify_edit_after_reuse();
            require(live.open_part(part.document_id)->session.undo(),"Annotation edit after reuse restoration failed");update_sources();
        }
        require(live.open_part(part.document_id)->session.undo(),"Existing Sketch fixture restoration failed");update_sources();verify();
    }
    auto invalid=live.open_part(part.document_id)->session.document();
    auto body=invalid.body_history.bodies().front();body.scope.placement.x+=1;invalid.body_history.update_body(body);
    live.open_part(part.document_id)->session.commit(invalid,{calculated});update_sources();
    require(!app::current_assembly_annotation_material(live,view),"Changed Body placement reused descendant material proof");
}
