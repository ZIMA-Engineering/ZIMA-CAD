// Replacing a root scene must invalidate its references immediately, while
// unchanged nested source packets may retain their independently prepared data.
void verify_reference_publication_reuse() {
    using Snapshot=std::shared_ptr<const app::AssemblyReferenceSnapshot>;
    kernel::BodyResult material;
    material.mesh.vertices={{0,0,0},{10,0,0},{0,10,0}};material.mesh.triangles={0,1,2};
    auto plane=std::make_shared<kernel::SurfaceGeometry>();
    material.mesh.triangle_references={{"publication-feature","native-face",{},plane}};
    material.mesh.original_references.vertices=material.mesh.vertices;
    material.mesh.original_references.triangles=material.mesh.triangles;
    material.mesh.original_references.triangle_references=material.mesh.triangle_references;
    auto leaf=assembly::AssemblyDocument::create_default();
    auto part=assembly::AssemblyDocument::create_part_occurrence("Part","publication-part",{},material);
    part.placement={17,23,-9,21,-32,41};leaf.components.push_back(part);leaf.synchronize_history();
    auto root_document=assembly::AssemblyDocument::create_default();
    auto child=assembly::AssemblyDocument::create_assembly_occurrence("Leaf",leaf.document_id,{},leaf);
    child.placement={31,-19,7,28,11,-37};root_document.components.push_back(child);
    child.occurrence_id="publication-second-leaf";child.placement={-53,21,17,-23,41,15};
    root_document.components.push_back(child);root_document.synchronize_history();
    workspace::Workspace live;live.add_assembly(leaf);live.add_assembly(root_document);
    const auto id=root_document.document_id;live.activate(id);live.display_top_level(id);
    auto* root=live.open_assembly(id);viewer::MeshView view;
    const auto snapshot=[&]{return view.property("preparedAssemblyReferences").value<Snapshot>();};
    const auto publish=[&](Snapshot previous={}) {
        view.setProperty("assemblyReferenceSceneDocument",QVariant{});
        view.setProperty("preparedAssemblyReferences",QVariant{});
        view.set_mesh(root->session.document().build_scene());
        require(!app::prepared_displayed_assembly_references(live,view),"Replacement exposed stale root references");
        view.setProperty("assemblyReferenceSceneDocument",QString::fromStdString(id));
        view.setProperty("assemblyReferenceSceneGeneration",QVariant::fromValue<qulonglong>(root->session.data_generation()));
        view.setProperty("assemblyReferenceScenePublication",QVariant::fromValue<qulonglong>(view.base_mesh_revision()));
        static_cast<void>(app::prepared_assembly_reference_geometry(live,view,id,previous));
        const auto current=snapshot();
        const auto equal=[](const auto& a,const auto& b) {
            require(document::serialize_viewer_reference_geometry(a)==document::serialize_viewer_reference_geometry(b),
                "Republished exact references differ from independent native preparation");
        };
        equal(current->prepared->geometry,assembly::scene_reference_geometry(root->session.document(),view.mesh().original_references));
        for(const auto& nested:*current->prepared->nested)
            equal(nested.references(),assembly::scene_reference_geometry(live.open_assembly(nested.document_id)->session.document(),
                nested.source->mesh.original_references));
        return current;
    };
    auto previous=publish();
    require(view.property("assemblyParallelReferencePreparationCount").toULongLong()==
        (qEnvironmentVariableIsSet("ZIMA_FORCE_ASSEMBLY_REFERENCE_THREADS")?1u:0u),
        "Exact reference preparation did not exercise the requested scheduling path");
    require(previous->prepared->nested->size()==1,"Repeated source was prepared more than once");
    auto inserted=root->session.document();
    auto added=assembly::AssemblyDocument::create_part_occurrence("Added","publication-added",{},material);
    added.placement={120,-40,70,25,-20,35};inserted.components.push_back(added);inserted.synchronize_history();
    root->session.commit(inserted);auto current=publish(previous);
    require(current->prepared!=previous->prepared&&current->prepared->nested==previous->prepared->nested,
        "Independent insertion did not isolate root and reuse identical nested references");
    require(root->session.undo(),"Insertion reference Undo failed");previous=current;current=publish(previous);
    require(current->prepared->nested==previous->prepared->nested,"Root insertion Undo discarded unchanged nested inputs");
    require(root->session.redo(),"Insertion reference Redo failed");previous=current;current=publish(previous);
    require(current->prepared->nested==previous->prepared->nested,"Root insertion Redo discarded unchanged nested inputs");
    auto moved=root->session.document();moved.components.front().placement.rotation_y+=27;
    moved.components.front().placement.x+=41;root->session.commit(moved);previous=current;current=publish(previous);
    require(current->prepared->nested==previous->prepared->nested,"Root frame edit discarded leaf-local references");
    auto changed_leaf=live.open_assembly(leaf.document_id)->session.document();
    changed_leaf.components.front().placement.rotation_z+=31;
    live.open_assembly(leaf.document_id)->session.commit(changed_leaf);previous=current;current=publish(previous);
    require(current->prepared->nested!=previous->prepared->nested,
        "Changed internal frames reused old analytic supports despite unchanged packet identity");
    const auto update_sources=[&] {
        auto next=root->session.document();
        const auto source=assembly::AssemblyDocument::create_assembly_occurrence("Leaf",leaf.document_id,{},
            live.open_assembly(leaf.document_id)->session.document());
        for(auto& component:next.components)if(component.source_document_id==leaf.document_id) {
            component.calculated_source=source.calculated_source;component.nested_snapshot=source.nested_snapshot;
        }
        root->session.update_source_geometry(next);
    };
    update_sources();previous=current;current=publish(previous);
    require(current->prepared->nested!=previous->prepared->nested,"Replaced immutable source packet reused old references");
    const auto retained=document::serialize_viewer_reference_geometry(current->prepared->nested->front().references());
    auto geometry=material;geometry.mesh.vertices[1].x=23;
    geometry.mesh.original_references.vertices=geometry.mesh.vertices;
    changed_leaf=live.open_assembly(leaf.document_id)->session.document();
    changed_leaf.components.front().calculated_source=geometry;
    live.open_assembly(leaf.document_id)->session.commit(changed_leaf);update_sources();previous=current;current=publish(previous);
    require(current->prepared->nested!=previous->prepared->nested,"Changed source geometry reused old nested references");
    require(document::serialize_viewer_reference_geometry(previous->prepared->nested->front().references())==retained,
        "Changed source preparation mutated a retained reference reader");
    previous=current;root->runtime_identity=std::make_shared<const int>(0);current=publish(previous);
    require(current->prepared->nested!=previous->prepared->nested,"Reopened runtime reused another root's cache");
    const auto stable=document::serialize_viewer_reference_geometry(previous->prepared->nested->front().references());
    auto changed_root=root->session.document();changed_root.components.erase(changed_root.components.begin(),changed_root.components.begin()+2);
    changed_root.synchronize_history();root->session.commit(changed_root);current=publish(previous);
    require(current->prepared->nested->empty(),"Removed source remained in the new nested collection");
    require(document::serialize_viewer_reference_geometry(previous->prepared->nested->front().references())==stable,
        "Republishing mutated a retained reference reader");
    std::cout<<"Assembly reference publication: insertion, repeated sources, Undo/Redo, root/internal frames, source geometry, runtime identity and removal passed\n";
}
