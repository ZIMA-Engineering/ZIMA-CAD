// Included after the derived-copy test helpers. These equations do not use
// Pattern's point/translation helper as their geometry oracle.
static void pattern_exclusion_contract() {
    for(const auto* invalid:{"", "copy-0", "copy-01", "copy--1", "copy-1000",
            "copy-x0-y0-z0", "copy-x01-y0-z0", "copy-x1000-y0-z0",
            "copy-x-2147483648-y0-z0", "copy-x1-y0-z0-extra"})
        require(!kernel::valid_pattern_exclusion(invalid),"Invalid exclusion identity accepted");
    for(const auto* valid:{"copy-1", "copy-999", "copy-x-1-y2-z0", "copy-x0-y0-z999"})
        require(kernel::valid_pattern_exclusion(valid),"Valid exclusion identity rejected");
    kernel::PatternRequest grid;
    grid.linear[0].count=3;grid.linear[0].spacing=20;
    grid.linear[1].local_axis=1;grid.linear[1].count=2;
    grid.linear[1].spacing=30;grid.linear[1].direction={0,1,0};
    grid.excluded_copies={"copy-x1-y0-z0","copy-x2-y1-z0"};
    grid=kernel::validated_pattern(grid);
    require(kernel::pattern_enabled_copy_count(grid)==3,"2D Pattern did not exclude exactly two copies");
    const auto persisted=grid.excluded_copies;
    grid.linear[0].count=2;grid=kernel::validated_pattern(grid);
    require(kernel::pattern_enabled_copy_count(grid)==2&&grid.excluded_copies==persisted,
        "Shrinking a Pattern dropped the retained identity");
    grid.linear[0].count=3;grid=kernel::validated_pattern(grid);
    require(!kernel::pattern_copy_enabled(grid,5),"Restoring a Pattern enabled a previously excluded slot");
    std::swap(grid.linear[0],grid.linear[1]);grid=kernel::validated_pattern(grid);
    require(!kernel::pattern_copy_enabled(grid,2)&&!kernel::pattern_copy_enabled(grid,5),
        "Reordering grid directions moved exclusions to different coordinates");
    std::swap(grid.linear[0],grid.linear[1]);grid=kernel::validated_pattern(grid);

    document::DerivedCopyParameters parameters;
    parameters.source_ids={"source"};parameters.pattern=grid;
    parameters.reference={{},"pattern:origin","origin:axis:z"};
    const nlohmann::json persisted_parameters=parameters;
    require(persisted_parameters.get<document::DerivedCopyParameters>()==parameters,
        "Native Pattern parameters lost their excluded identities");
    auto invalid=grid;invalid.excluded_copies.insert("copy-x0-y0-z0");
    rejects([&]{static_cast<void>(kernel::validated_pattern(invalid));});

    kernel::OcctKernel engine;
    const auto source=engine.evaluate_history({kernel::HistoryOperation{"source",box(2)}}).back();
    const auto changed=engine.pattern_body(source,grid,"pattern");
    close(changed.volume,3*source.volume);close(changed.surface_area,3*source.surface_area);
    require(changed.has_solid()&&changed.volume_integrals&&source.volume_integrals,
        "Enabled copies lost their physical properties");
    const auto center=source.volume_integrals->centroid;
    // Remaining coordinates are (2,0), (0,1), (1,1).
    close(changed.volume_integrals->centroid.x,center.x+20);
    close(changed.volume_integrals->centroid.y,center.y+20);
    close(changed.volume_integrals->centroid.z,center.z);
    for(const auto& face:changed.mesh.triangle_references)
        for(const auto& id:grid.excluded_copies)
            require(!face.semantic_key.starts_with("pattern:"+id+":"),"An excluded copy remains selectable");
    auto all=grid;all.excluded_copies.clear();
    const auto complete=engine.pattern_body(source,all,"pattern");
    require(complete.source_fingerprint!=changed.source_fingerprint,
        "Changing an exclusion reused the old calculation identity");
    for(const auto& face:changed.mesh.triangle_references)
        require(std::ranges::any_of(complete.mesh.triangle_references,[&](const auto& original){
            return original.owner_id==face.owner_id&&original.semantic_key==face.semantic_key&&
                original.instance_path==face.instance_path;
        }),"Excluding a copy renumbered a surviving face");
    for(unsigned i=1;i<all.count;++i)all.excluded_copies.insert(kernel::pattern_copy_id(all,i));
    const auto empty=engine.pattern_body(source,all,"pattern");
    require(!empty.has_solid()&&!empty.kernel_shape.empty()&&empty.mesh.triangles.empty()&&
        !empty.surface_centroid&&!empty.volume_integrals,"All excluded copies did not produce a valid empty result");
    close(empty.volume,0);close(empty.surface_area,0);
    const auto reopened=document::load_body_result(document::serialize_body_result(empty));
    require(!reopened.has_solid()&&!reopened.kernel_shape.empty(),"Empty Pattern did not survive native result readback");
    kernel::BodyResult absent;
    rejects([&]{static_cast<void>(engine.pattern_body(absent,all,"pattern"));});

    kernel::PatternRequest circle;circle.circular=true;circle.count=6;
    circle.excluded_copies={"copy-1","copy-4"};circle=kernel::validated_pattern(circle);
    const auto circular=engine.pattern_body(source,circle,"ring");
    close(circular.volume,3*source.volume);
    // 120°, 180° and 300°: sum of cosines=-1 and sum of sines=0.
    close(circular.volume_integrals->centroid.x,-center.x/3);
    close(circular.volume_integrals->centroid.y,-center.y/3);
    close(circular.volume_integrals->centroid.z,center.z);

    kernel::HistoryOperation stock{"stock",test::ProfilePrism{20,20,20}};
    test::ProfilePrism hole{4,4,1};hole.translation={2,2,-2};
    auto through=static_cast<kernel::ExtrusionRequest>(hole);
    through.extent=kernel::ExtrusionRequest::Extent::ThroughAll;
    kernel::HistoryOperation cut{"cut",through,kernel::BooleanOperation::Subtract};
    kernel::HistoryOperation pattern;pattern.owner_id="cut-pattern";
    pattern.operation=kernel::BooleanOperation::Subtract;
    kernel::BodyHistoryScope scope;scope.source_feature_id="cut";
    scope.combination=kernel::BodyCombination::Pattern;
    scope.pattern.linear[0].count=4;scope.pattern.linear[0].spacing=4;
    pattern.feature_copy=scope;
    std::vector<kernel::HistoryOperation> history{stock,cut,pattern};
    kernel::OcctKernel warm;
    auto boundaries=warm.evaluate_history(history);
    for(const std::set<std::string>& excluded:std::vector<std::set<std::string>>{
            {"copy-x1-y0-z0"},{"copy-x1-y0-z0","copy-x3-y0-z0"},
            {"copy-x1-y0-z0","copy-x2-y0-z0","copy-x3-y0-z0"},{}}) {
        history.back().feature_copy->pattern.excluded_copies=excluded;
        const auto next=warm.evaluate_history_incremental(history,boundaries);
        kernel::OcctKernel cold;const auto expected=cold.evaluate_history(history);
        close(next.back().volume,8000-320*(4-excluded.size()));
        compare_calculation(next.back(),expected.back());
        boundaries=next;
        for(auto& boundary:boundaries)
            boundary=document::load_body_result(document::serialize_body_result(boundary));
    }
    auto& disabled=history.back().feature_copy->pattern;
    disabled.excluded_copies={"copy-x1-y0-z0","copy-x2-y0-z0","copy-x3-y0-z0"};
    auto nested=pattern;nested.owner_id="nested-pattern";
    nested.feature_copy->source_feature_id="cut-pattern";
    history.push_back(nested);
    close(engine.evaluate_history(history).back().volume,7680);
    history[2].feature_copy->source_feature_id="missing-source";
    rejects([&]{static_cast<void>(engine.evaluate_history(history));});

    auto source_part=document::PartDocument::create_default();
    auto source_feature=test::rectangular_feature(source_part,{2,5,7});
    source_feature.placement.x=4;source_feature.placement.y=2;source_feature.placement.z=1;
    document::BodyHistoryGraph source_graph;
    static_cast<void>(source_graph.create_body("Source Body"));
    source_graph.insert({document::PartHistoryKind::Feature,source_feature.id});
    source_part.history={source_feature};source_part.set_body_history(source_graph);
    source_part.physical_parameters["MASS_DENSITY"]="7850";
    source_part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    const auto source_file=std::filesystem::temp_directory_path()/(source_part.document_id+".prtz");
    const auto source_boundaries=engine.evaluate_history(source_part.kernel_operations());
    source_part.save(source_file,source_boundaries);
    auto assembly=assembly::AssemblyDocument::create_default();
    auto component=assembly::AssemblyDocument::create_part_occurrence("Source",source_part.document_id,source_file,source_boundaries.back());
    component.density_kg_mm3=7.85e-6;
    auto group=assembly::AssemblyDocument::create_part_occurrence("Pattern","source-part",{},{});
    group.derived_copy=document::DerivedCopyParameters{{component.occurrence_id},
        {{},group.occurrence_id+":origin","origin:axis:z"}};
    group.derived_copy->pattern=grid;
    assembly.components={component,group};
    assembly.calculate_derived_copies(engine);
    const auto verify_group=[&](const auto& document,std::size_t count) {
        const auto* result=document.find_occurrence(group.occurrence_id);
        require(result&&result->nested_snapshot.size()==count,"Assembly exclusion changed occurrence count");
        close(result->calculated_source->volume,count*source.volume);
        require(result->nested_mass_kg.has_value(),"Assembly Pattern lost known mass");
        close(*result->nested_mass_kg,count*source.volume*7.85e-6);
        for(const auto& occurrence:result->nested_snapshot)
            require(!result->derived_copy->pattern->excluded_copies.contains(occurrence.occurrence_id),
                "Disabled Assembly occurrence remains selectable");
    };
    verify_group(assembly,3);
    assembly::AssemblySession session(assembly);
    auto all_disabled=assembly;
    auto& definition=*all_disabled.components.back().derived_copy->pattern;
    for(unsigned index=1;index<kernel::pattern_instance_count(definition);++index)
        definition.excluded_copies.insert(kernel::pattern_copy_id(definition,index));
    all_disabled.calculate_derived_copies(engine);session.commit(all_disabled);
    verify_group(session.document(),0);
    require(session.undo(),"Assembly exclusion Undo failed");verify_group(session.document(),3);
    require(session.redo(),"Assembly exclusion Redo failed");verify_group(session.document(),0);
    const auto native=std::filesystem::temp_directory_path()/(assembly.document_id+".asmz");
    session.document().save(native);
    auto restored=assembly::AssemblyDocument::load(native);std::filesystem::remove(native);
    require(!restored.components.front().source_missing&&restored.components.front().calculated_source->has_solid(),
        "Native Assembly did not hydrate its saved Part source");
    verify_group(restored,0);
    restored.components.back().derived_copy->pattern->excluded_copies.clear();
    restored.calculate_derived_copies(engine);verify_group(restored,5);
    const auto full_snapshot=restored.components.back().nested_snapshot;
    restored.components.back().derived_copy->pattern->excluded_copies=grid.excluded_copies;
    restored.calculate_derived_copies(engine);verify_group(restored,3);
    for(const auto& occurrence:restored.components.back().nested_snapshot)
        require(std::ranges::any_of(full_snapshot,[&](const auto& prior){return prior==occurrence;}),
            "Assembly exclusion changed a surviving occurrence identity or placement");
    std::filesystem::remove(source_file);
    std::cout<<"Pattern exclusion: stable grid identities, source protection, physical integrals, empty results, "
        "native parameter/result readback, cold/incremental cuts, nested empty copies and Assembly Undo/Redo passed\n";
}
