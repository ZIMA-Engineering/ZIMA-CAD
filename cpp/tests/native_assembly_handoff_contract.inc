namespace {
void verify_many_source_handoff(const std::filesystem::path& directory,
        const zima::document::PartDocument& model,
        const std::vector<zima::kernel::BodyResult>& boundaries) {
    using namespace zima;using namespace zima::workspace;
    auto root=assembly::AssemblyDocument::create_default();
    std::vector<document::PartDocument> parts;
    std::vector<std::filesystem::path> paths;
    for(int i=0;i<17;++i) {
        auto part=model;
        part.document_id=document::PartDocument::create_default().document_id;
        part.name="Retained source "+std::to_string(i);
        auto path=directory/("retained-source-"+std::to_string(i)+".prtz");
        part.save(path,boundaries);
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence(
            part.name,part.document_id,path,boundaries.back());
        occurrence.placement.x=i*37.;occurrence.placement.rotation_z=i*13.;
        root.components.push_back(std::move(occurrence));
        parts.push_back(std::move(part));paths.push_back(std::move(path));
    }
    const auto path=directory/"many-retained-sources.asmz";root.save(path);
    const auto scene=[](const auto& value) {
        kernel::BodyResult packet;packet.mesh=value.build_scene();
        return document::serialize_body_result(packet);
    };
    const auto expected=scene(assembly::AssemblyDocument::load(path));
    const auto calculations=kernel::body_calculation_count.load();
    Workspace loaded;
    const auto id=insert_native_document(loaded,read_native_document(path));
    require(scene(loaded.open_assembly(id)->session.document())==expected,
        "Many-source handoff changed placed geometry or occurrence references");
    // Open out of loading order: every retained source must still own its
    // exact authored document and history boundaries after the queue grows.
    for(std::size_t offset=0;offset<parts.size();++offset) {
        const auto i=(offset*7)%parts.size();
        require(loaded.open_cached_part_source(paths[i],parts[i].document_id),
            "Many-source handoff lost a retained Part");
        const auto& session=loaded.open_part(parts[i].document_id)->session;
        require(session.document().serialized(session.calculated_boundaries())==parts[i].serialized(boundaries),
            "Many-source handoff changed authored content, cache or history identity");
    }
    loaded.refresh_source_geometry();
    require(scene(loaded.open_assembly(id)->session.document())==expected &&
            kernel::body_calculation_count.load()==calculations,
        "Many-source promotion recalculated material or changed the Assembly");
    std::cout<<"Native handoff: 17 unique sources, out-of-order promotion, exact native boundaries and placed references passed\n";
}

void verify_nested_hydration_handoff(const std::filesystem::path& directory,
        const zima::document::PartDocument& model,
        const std::vector<zima::kernel::BodyResult>& boundaries) {
    using namespace zima;using namespace zima::workspace;namespace fs=std::filesystem;
    const auto part_path=directory/"handoff-leaf.prtz";
    const auto base_path=directory/"handoff-base.asmz";
    const auto middle_path=directory/"handoff-middle.asmz";
    const auto root_path=directory/"handoff-root.asmz";
    model.save(part_path,boundaries);
    auto base=assembly::AssemblyDocument::create_default();
    base.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "leaf",model.document_id,part_path,boundaries.back()));
    base.components.front().placement.x=7;
    base.save(base_path);
    auto middle=assembly::AssemblyDocument::create_default();
    for(int repeat=0;repeat<2;++repeat) {
        auto item=assembly::AssemblyDocument::create_assembly_occurrence("base",base.document_id,base_path,base);
        item.placement.y=31*repeat;item.placement.rotation_z=35*repeat;
        middle.components.push_back(std::move(item));
    }
    middle.save(middle_path);
    auto root=assembly::AssemblyDocument::create_default();
    root.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence(
        "middle",middle.document_id,middle_path,middle));
    root.components.front().placement.z=-13;root.save(root_path);
    const auto scene=[](const auto& doc) {
        kernel::BodyResult body;body.mesh=doc.build_scene();
        return document::serialize_body_result(body);
    };
    const auto expected=scene(assembly::AssemblyDocument::load(root_path));
    const auto expected_base=assembly::AssemblyDocument::load(base_path).serialized();
    const auto expected_middle_native=assembly::AssemblyDocument::load(middle_path).serialized();
    const auto calculations=kernel::body_calculation_count.load();
    Workspace cold;
    const auto root_id=insert_native_document(cold,read_native_document(root_path));
    const auto original=cold.open_assembly(root_id)->session.document().components.front().calculated_source;
    require(cold.open_cached_assembly_source(base_path,base.document_id)&&
            cold.open_cached_assembly_source(middle_path,middle.document_id),
        "Nested hydration did not retain both authored Assembly levels before first refresh");
    require(cold.open_assembly(middle.document_id)->session.document().serialized()==expected_middle_native&&
            cold.open_assembly(base.document_id)->session.document().serialized()==expected_base,
        "Nested hydration changed authored native definitions");
    for(int repeat=0;repeat<3;++repeat) {
        cold.refresh_source_geometry();
        const auto& current=cold.open_assembly(root_id)->session.document();
        require(current.components.front().calculated_source.shares_with(original)&&scene(current)==expected,
            "First or repeated refresh rebuilt hydrated nested geometry or changed exact reference packets");
    }
    require(cold.remove(base.document_id)&&cold.remove(middle.document_id),"Cannot close hydrated sources");
    cold.refresh_source_geometry();
    require(cold.open_assembly(root_id)->session.document().components.front().calculated_source.shares_with(original),
        "Closing unchanged hydrated sources replaced root geometry");
    require(cold.open_cached_assembly_source(base_path,base.document_id),"Cannot reopen hydrated base");
    auto moved=cold.open_assembly(base.document_id)->session.document();
    moved.components.front().placement.x+=23;
    cold.open_assembly(base.document_id)->session.commit(moved);cold.refresh_source_geometry();
    auto expected_middle=middle;
    for(auto& child:expected_middle.components) {
        const auto source=assembly::AssemblyDocument::create_assembly_occurrence(child.name,base.document_id,base_path,moved);
        child.calculated_source=source.calculated_source;child.nested_snapshot=source.nested_snapshot;
    }
    auto expected_root=root;
    const auto changed_source=assembly::AssemblyDocument::create_assembly_occurrence("middle",middle.document_id,middle_path,expected_middle);
    expected_root.components.front().calculated_source=changed_source.calculated_source;
    expected_root.components.front().nested_snapshot=changed_source.nested_snapshot;
    const auto edited=scene(expected_root);
    require(edited!=expected&&scene(cold.open_assembly(root_id)->session.document())==edited,
        "Hydrated hierarchy ignored an unsaved descendant placement or changed reference identity");
    require(cold.open_assembly(base.document_id)->session.undo(),"Hydrated Assembly Undo failed");
    cold.refresh_source_geometry();require(scene(cold.open_assembly(root_id)->session.document())==expected,
        "Hydrated hierarchy Undo did not restore exact geometry");
    require(cold.open_assembly(base.document_id)->session.redo(),"Hydrated Assembly Redo failed");
    cold.refresh_source_geometry();require(scene(cold.open_assembly(root_id)->session.document())==edited,
        "Hydrated hierarchy Redo did not restore exact geometry");
    // A current open Assembly overrides a background read made before it opened.
    auto delayed=read_native_document(root_path);
    Workspace authoritative;authoritative.add_assembly(moved,base_path);
    const auto authoritative_id=insert_native_document(authoritative,std::move(delayed));
    authoritative.refresh_source_geometry();
    require(scene(authoritative.open_assembly(authoritative_id)->session.document())==edited,
        "Hydration overwrote an authoritative unsaved nested Assembly");
    // A changed native Assembly rejects adoption. Its current descendants must
    // propagate even though the parent file stamp itself has not changed.
    auto pending=read_native_document(root_path);
    moved.save(base_path);fs::last_write_time(base_path,fs::last_write_time(base_path)+std::chrono::seconds(2));
    Workspace raced;const auto raced_id=insert_native_document(raced,std::move(pending));
    require(!raced.open_cached_assembly_source(base_path,base.document_id),
        "Hydration adopted an Assembly changed during preparation");
    raced.refresh_source_geometry();
    require(scene(raced.open_assembly(raced_id)->session.document())==edited,
        "Changed nested file failed to invalidate retained parent geometry");
    // Reopen uses only native files; the in-memory handoff is disposable.
    require(scene(assembly::AssemblyDocument::load(root_path))==edited,
        "Native reopen disagrees with current hydrated source geometry");
    require(kernel::body_calculation_count.load()==calculations,
        "Nested hydration or display refresh calculated material");
    std::cout<<"Nested Assembly hydration: three levels, repeated sources, exact references, open/disk invalidation and Undo/Redo passed\n";
}
}
