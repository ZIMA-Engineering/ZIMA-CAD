// Independent pre-optimization copy/filter oracle.
inline kernel::ViewerMesh reference_part_sketch_annotation_delta(const document::PartDocument& doc,
        const kernel::BodySnapshot& source) {
    const bool calculated_sketch=std::ranges::any_of(doc.history,[](const auto& feature) {
        return feature.feature_kind==document::FeatureKind::Feature&&feature.feature.type==document::FeatureType::Sketch;
    });
    // Feature Sketch references are already present in its native calculated
    // packet. Consume those exact authored identities instead of generating a
    // second reference representation for the annotation layer.
    auto mesh=calculated_sketch?source.get().mesh:document::component_source(doc,{}).mesh;
    mesh.vertices.clear();mesh.triangles.clear();mesh.triangle_references.clear();
    std::unordered_set<std::string> owners;
    for(const auto& sketch:doc.sketches) {
        owners.insert(sketch.id);owners.insert(sketch.owner_container_id);
        if(const auto* feature=doc.find_container(sketch.owner_container_id))owners.insert(feature->container_origin.id);
    }
    const auto unrelated=[&](const auto& item){return !owners.contains(item.reference.owner_id);};
    std::erase_if(mesh.edges,unrelated);std::erase_if(mesh.points,unrelated);std::erase_if(mesh.axes,unrelated);
    std::erase_if(mesh.dimensions,unrelated);std::erase_if(mesh.images,unrelated);std::erase_if(mesh.constraint_markers,unrelated);
    auto& refs=mesh.original_references;
    std::erase_if(refs.edges,unrelated);std::erase_if(refs.points,unrelated);std::erase_if(refs.axes,unrelated);
    kernel::ViewerReferenceGeometry selected;
    std::map<std::uint32_t,std::uint32_t> indices;
    for(std::size_t i=0;i<refs.triangle_references.size();++i)if(owners.contains(refs.triangle_references[i].owner_id)) {
        selected.triangle_references.push_back(refs.triangle_references[i]);
        for(std::size_t j=0;j<3;++j) {
            const auto index=refs.triangles.at(3*i+j);
            const auto [entry,inserted]=indices.emplace(index,static_cast<std::uint32_t>(selected.vertices.size()));
            if(inserted)selected.vertices.push_back(refs.vertices.at(index));
            selected.triangles.push_back(entry->second);
        }
    }
    refs.vertices=std::move(selected.vertices);refs.triangles=std::move(selected.triangles);
    refs.triangle_references=std::move(selected.triangle_references);
    std::erase_if(mesh.annotation_frames,[&](const auto& frame){return !owners.contains(frame.first.first);});
    return mesh;
}
void verify_part_annotation_extraction(const document::PartDocument& doc,const kernel::BodySnapshot& source) {
    const auto before=document::serialize_body_result(source.get());
    kernel::BodyResult expected,actual;
    expected.mesh=reference_part_sketch_annotation_delta(doc,source);
    actual.mesh=app::part_sketch_annotation_delta(doc,source);
    require(document::serialize_body_result(actual)==document::serialize_body_result(expected),
        "Selective Sketch extraction changed ordered geometry, identity or metadata");
    require(actual.mesh.annotation_frames==expected.mesh.annotation_frames&&
        actual.mesh.assembly_packets==expected.mesh.assembly_packets,
        "Selective Sketch extraction changed frames or retained packet evidence");
    require(document::serialize_body_result(source.get())==before,
        "Selective Sketch extraction mutated its calculated source");
}
void verify_part_annotation_extraction_matrix() {
    for(bool calculated:{false,true})for(bool indexed:{false,true})for(int edit=0;edit<3;++edit) {
        auto doc=document::PartDocument::create_default();
        auto sketch=sketcher::Sketch::create_default();
        auto owner=calculated?document::PartDocument::create_feature_container(sketch.id):
            document::PartDocument::create_sketch_container();
        if(calculated)owner.feature.type=document::FeatureType::Sketch;
        sketch.owner_container_id=owner.id;
        static_cast<void>(sketch.add_segment(13+edit,17,29,41-edit));
        doc.history={owner};doc.sketches={sketch};
        kernel::BodyResult body;
        auto& mesh=body.mesh;
        // Interleave material, authored owner, Sketch and Origin objects to
        // verify filtering without changing source order or reference indices.
        for(const auto& id:{std::string("unrelated-material"),sketch.id,owner.id,owner.container_origin.id,
                std::string("unrelated-tail")}) {
            const double n=static_cast<double>(mesh.vertices.size());
            const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
            mesh.vertices.insert(mesh.vertices.end(),{{n,0,0},{n+1,0,0},{n,1,0}});
            mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2});
            mesh.triangle_references.push_back({id,"face"});
            kernel::ViewerEdge edge;edge.reference={id,"wire"};
            edge.points={{n,0,0},{n+1,2,3}};edge.overlay=true;edge.color="#17a2bf";
            edge.measured_length=std::sqrt(14.);mesh.edges.push_back(edge);
            kernel::ViewerPoint point;point.reference={id,"point"};point.position={n,1,2};mesh.points.push_back(point);
            kernel::ViewerAxis axis;axis.reference={id,"axis"};axis.point={n,3,4};axis.direction={0,1,0};mesh.axes.push_back(axis);
            kernel::ViewerDimension dimension;dimension.reference={id,"dimension"};dimension.value=n+17;mesh.dimensions.push_back(dimension);
            kernel::ViewerConstraintMarker marker;marker.reference={id,"constraint"};mesh.constraint_markers.push_back(marker);
            kernel::ViewerImage image;image.reference={id,"image"};mesh.images.push_back(image);
            auto& frame=mesh.annotation_frames[{id,"exact-occurrence"}];frame.include({n,1,2});frame.include({n+2,3,4});
        }
        mesh.original_references.vertices=mesh.vertices;mesh.original_references.triangles=mesh.triangles;
        mesh.original_references.triangle_references=mesh.triangle_references;
        mesh.original_references.edges=mesh.edges;mesh.original_references.points=mesh.points;mesh.original_references.axes=mesh.axes;
        if(indexed){mesh.triangle_references.compact();mesh.original_references.triangle_references.compact();}
        mesh.assembly_packets.push_back(std::make_shared<const kernel::ViewerMesh>());
        if(edit==2){doc.sketches.clear();if(!calculated)doc.history.clear();}
        const kernel::BodySnapshot source{std::move(body)};
        verify_part_annotation_extraction(doc,source);
        app::DescendantAnnotationPass pass;
        const auto first=pass.part(doc,source);
        static_cast<void>(pass.part(doc,source));
        require(pass.parts.size()==1&&pass.reused==1,"Same annotation input was extracted twice in one publication");
        auto different=source.get();different.mesh.points.at(1).position.x+=71.;
        const kernel::BodySnapshot changed_source{std::move(different)};
        kernel::BodyResult actual,expected;
        actual.mesh=pass.part(doc,changed_source);
        expected.mesh=reference_part_sketch_annotation_delta(doc,changed_source);
        require(pass.parts.size()==2&&document::serialize_body_result(actual)==document::serialize_body_result(expected),
            "Occurrence-specific calculated source reused another Part annotation packet");
        auto other_document=doc;other_document.sketches.clear();
        actual.mesh=pass.part(other_document,source);
        expected.mesh=reference_part_sketch_annotation_delta(other_document,source);
        require(pass.parts.size()==3&&document::serialize_body_result(actual)==document::serialize_body_result(expected),
            "Different authored document reused another annotation definition");
        actual.mesh=pass.parts.front().annotations;expected.mesh=first;
        require(document::serialize_body_result(actual)==document::serialize_body_result(expected),
            "Later annotation extraction mutated a retained occurrence input");
    }
    std::cout<<"Selective Sketch extraction: 12 calculated/authored, indexed/flat and changed/removed cases match copy/filter oracle\n";
}
