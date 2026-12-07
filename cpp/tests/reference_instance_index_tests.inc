void verify_reference_instance_index(const zima::kernel::BodyResult& material) {
    using namespace zima;
    using namespace assembly;
    int leaf_preparations=0;
    const kernel::BodySnapshot shared=kernel::BodySnapshot::deferred_scene(material,[&] {
        ++leaf_preparations;return material.mesh;
    },kernel::viewer_mesh_topology(material.mesh));
    auto inner=AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto item=AssemblyDocument::create_part_occurrence("Source","instance-index-part",{},shared);
        item.placement={17.*i,-8.,11.,23.,31.,-19.};inner.components.push_back(item);
    }
    auto group=AssemblyDocument::create_assembly_occurrence("Group",inner.document_id,{},inner);
    group.placement={31,-19,53,13,-21,17};
    auto repeated=group;repeated.occurrence_id="index-repeat";
    auto root=AssemblyDocument::create_default();root.components={group,repeated};
    int flattened=0;
    const auto counted=kernel::BodySnapshot::composed_scene(group.calculated_source.scene_independent_data(),
        [&inner,&flattened] {++flattened;return inner.build_scene();},group.calculated_source.scene_topology(),
        *group.calculated_source.composed_scene_local_references());
    for(auto& item:root.components)item.calculated_source=counted;
    ReferenceInstanceIndex index(root);
    require(flattened==0&&leaf_preparations==0&&index.source_count()==4&&index.occurrence_count()==11,
        "Instance reference index flattened or duplicated repeated source packets");
    const auto& original=material.mesh.original_references;
    std::vector<document::ConstructionReference> requested;
    for(const auto& parent:root.components)for(const auto& child:inner.components) {
        const auto path=InstancePath{}.child(parent.occurrence_id).child(child.occurrence_id).encoded();
        const auto append=[&](const auto& reference) {
            requested.push_back({path,reference.owner_id,reference.semantic_key});
            require(index.contains(requested.back()),"Instance lookup lost a source support");
        };
        if(!original.triangle_references.empty())append(original.triangle_references.front());
        if(!original.edges.empty())append(original.edges.front().reference);
        if(!original.points.empty())append(original.points.front().reference);
        if(!original.axes.empty())append(original.axes.front().reference);
    }
    const auto selected=index.select(requested);
    require(flattened==0&&leaf_preparations==1,"Selecting supports flattened a subassembly or duplicated its source");
    const auto full=root.build_drawing_scene().original_references;
    const auto expected=document::PlacementReferenceGeometryIndex(full,requested).select(requested);
    require(document::serialize_viewer_reference_geometry(selected)==document::serialize_viewer_reference_geometry(expected),
        "Instance support selection changed exact transformed geometry, side, path or order");
    require(flattened==1,"Independent flat oracle did not consume the shared subassembly once");
    auto moved=root;moved.components.back().placement={-70,33,-11,-31,17,29};
    ReferenceInstanceIndex moved_index(moved);
    const auto moved_full=moved.build_drawing_scene().original_references;
    require(document::serialize_viewer_reference_geometry(moved_index.select(requested))==
        document::serialize_viewer_reference_geometry(document::PlacementReferenceGeometryIndex(moved_full,requested).select(requested)),
        "Moved occurrence lost exact shared-source support placement");
    require(document::serialize_viewer_reference_geometry(index.select(requested))==document::serialize_viewer_reference_geometry(selected),
        "Occurrence edit changed an existing immutable reference input");
    moved.components.front().visible=false;
    ReferenceInstanceIndex hidden(moved);
    require(!hidden.contains(requested.front())&&hidden.contains(requested.back()),
        "Hidden coincident occurrence masked or replaced the remaining occurrence identity");
    moved.components.back().suppressed=true;
    ReferenceInstanceIndex suppressed(moved);
    require(!suppressed.contains(requested.back()),"Suppressed occurrence remained a reference source");
    auto replaced=root;
    auto empty=inner;for(auto& item:empty.components)item.calculated_source={};
    const auto empty_group=AssemblyDocument::create_assembly_occurrence("Empty",inner.document_id,{},empty);
    replaced.components.front().calculated_source=empty_group.calculated_source;
    ReferenceInstanceIndex changed(replaced);
    require(!changed.contains(requested.front())&&changed.contains(requested.back()),
        "Changed source reused another occurrence's old reference geometry");
    auto missing=requested.front();missing.instance_path="bad-path";
    require(!index.contains(missing)&&index.select({missing}).vertices.empty(),
        "Invalid occurrence path resolved against an unrelated source");
    std::cout<<"Instance reference sources: repeated/coincident/nested/transformed, visibility, suppression and replacement passed\n";
}

int profile_reference_instances(const std::filesystem::path& input) {
    using namespace zima;using namespace assembly;
    using Clock=std::chrono::steady_clock;
    const auto elapsed=[](auto start){return std::chrono::duration<double,std::milli>(Clock::now()-start).count();};
    auto start=Clock::now();auto model=AssemblyDocument::load(input);
    std::cout<<"Instance source load_ms="<<elapsed(start)<<std::endl;
    std::vector<document::ConstructionReference> requested;
    const auto visit=[&](auto&& self,const kernel::BodySnapshot& source,
            const std::vector<OccurrenceSnapshot>& children,const std::string& path)->void {
        if(requested.size()>=48)return;
        if(source.composed_scene_local_references()) {
            const auto& outputs=source.scene_independent_data().body_outputs;
            for(const auto& child:children)if(child.visible&&!child.manually_suppressed&&!child.dependency_suppressed)
                self(self,outputs.at(child.occurrence_id),child.children,path+InstancePath{}.child(child.occurrence_id).encoded());
        } else {
            const auto& faces=source->mesh.original_references.triangle_references;
            const auto face=std::ranges::find_if(faces,[](const auto& value){return value.valid()&&value.surface;});
            if(face!=faces.end())requested.push_back({path+face->instance_path,face->owner_id,face->semantic_key});
        }
    };
    const auto suppressed=model.effectively_suppressed_occurrences();
    for(const auto& item:model.components)if(item.visible&&!suppressed.contains(item.occurrence_id))
        visit(visit,item.calculated_source,item.nested_snapshot,InstancePath{}.child(item.occurrence_id).encoded());
    require(!requested.empty(),"Instance reference benchmark has no exact face supports");
    start=Clock::now();ReferenceInstanceIndex index(model);
    const auto prepare_ms=elapsed(start);
    start=Clock::now();const auto selected=index.select(requested);
    const auto selection_ms=elapsed(start);
    start=Clock::now();const auto full=model.build_drawing_scene().original_references;
    const auto flatten_ms=elapsed(start);
    start=Clock::now();const auto expected=document::PlacementReferenceGeometryIndex(full,requested).select(requested);
    const auto full_select_ms=elapsed(start);
    require(document::serialize_viewer_reference_geometry(selected)==document::serialize_viewer_reference_geometry(expected),
        "Representative instance lookup differs from full-scene exact reference oracle");
    std::cout<<"Instance references sources="<<index.source_count()<<" instances="<<index.occurrence_count()
        <<" selected="<<requested.size()<<" prepare_ms="<<prepare_ms<<" selected_ms="<<selection_ms
        <<" full_scene_ms="<<flatten_ms<<" full_select_ms="<<full_select_ms<<std::endl;
    const auto output=std::filesystem::temp_directory_path()/("zima-instance-save-"+model.document_id+".asmz");
    require(!std::filesystem::exists(output),"Instance benchmark output already exists");
    const auto definition=model.serialized();
    start=Clock::now();model.save(output);
    const auto save_ms=elapsed(start);
    const auto reopened=AssemblyDocument::load(output,{},false);
    require(reopened.serialized()==definition,"Instance Save changed native authored definition or source paths");
    std::cout<<"Instance native Save ms="<<save_ms<<" bytes="<<std::filesystem::file_size(output)
        <<" exact_reference_and_definition_oracles=passed\n";
    std::filesystem::remove(output);
    return 0;
}
