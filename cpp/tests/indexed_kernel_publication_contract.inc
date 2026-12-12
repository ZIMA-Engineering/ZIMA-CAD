namespace indexed_kernel_publication_contract {
static void verify_private_reference_terminal(bool placed_body) {
    kernel::AggregatePropertyScope properties(kernel::AggregatePropertyDemand::Deferred);
    test::CircularExtrusion cylinder{10,15};
    kernel::HistoryOperation first{"private-cylinder",static_cast<kernel::ExtrusionRequest>(cylinder)};
    auto& authored=std::get<kernel::ExtrusionRequest>(first.primitive);
    authored.centerlines.origin_enabled=true;
    authored.centerlines.origin_id="authored-origin";
    if(placed_body)first.body.id="private-body";
    kernel::OcctKernel baseline_kernel,prepared_kernel;
    kernel::HistoryOutputPolicy normal;normal.final_boundary_first=true;
    const auto full=baseline_kernel.evaluate_history_recovering({first},{},normal);
    const auto reference=full.back().mesh.triangle_references.front();
    auto private_policy=normal;
    private_policy.terminal_references_only=true;
    private_policy.reference_output_owners[first.owner_id].emplace(
        reference.owner_id,reference.semantic_key,reference.instance_path);
    const auto prepared=prepared_kernel.evaluate_history_recovering({first},{},private_policy);
    require(prepared.size()==1&&prepared.back().calculation_errors.empty(),
        "Private reference terminal failed");
    require(prepared.back().mesh.triangles.empty()&&
        !prepared.back().mesh.original_references.triangles.empty(),
        "Private terminal published an unused Body scene or lost its requested face");
    require(std::ranges::any_of(prepared.back().mesh.original_references.triangle_references,
        [&](const auto& face){return face.owner_id==reference.owner_id&&face.semantic_key==reference.semantic_key;}),
        "Private terminal lost the requested exact face identity");
    cylinder.translation={40,0,0};
    kernel::HistoryOperation second{"next-cylinder",static_cast<kernel::ExtrusionRequest>(cylinder)};
    if(placed_body)second.body=first.body;
    const auto complete=prepared_kernel.evaluate_history_recovering({first,second},prepared,normal);
    const auto expected=baseline_kernel.evaluate_history_recovering({first,second},full,normal);
    require(complete.back().calculation_errors.empty()&&!complete.back().mesh.triangles.empty(),
        "Private terminal could not continue into a complete Body");
    kernel::BodyResult actual_mesh,expected_mesh;
    actual_mesh.mesh=complete.back().mesh;expected_mesh.mesh=expected.back().mesh;
    require(document::serialize_body_result(actual_mesh,false,false)==
        document::serialize_body_result(expected_mesh,false,false),
        "Private terminal changed the continued geometry or reference identities");
    const auto restored=prepared_kernel.evaluate_history_recovering({first},prepared,normal);
    require(!restored.back().mesh.triangles.empty(),
        "Complete output request reused a private reference-only terminal");
    actual_mesh.mesh=restored.back().mesh;expected_mesh.mesh=full.back().mesh;
    if(document::serialize_body_result(actual_mesh,false,false)!=
            document::serialize_body_result(expected_mesh,false,false)) {
        const auto difference=nlohmann::json::diff(
            document::serialize_body_result(expected_mesh,false,false),
            document::serialize_body_result(actual_mesh,false,false));
        std::size_t count{};
        for(const auto& item:difference) {
            std::cerr<<item.at("op")<<' '<<item.at("path");
            if(item.contains("value")&&item.at("value").is_primitive())
                std::cerr<<' '<<item.at("value").dump().substr(0,160);
            std::cerr<<'\n';
            if(++count==20)break;
        }
    }
    require(document::serialize_body_result(actual_mesh,false,false)==
        document::serialize_body_result(expected_mesh,false,false),
        "Restoring complete output lost authored reference history");
    kernel::OcctKernel cold_kernel;
    const auto cold=cold_kernel.evaluate_history_recovering({first},prepared,normal);
    actual_mesh.mesh=cold.back().mesh;
    require(cold.back().calculation_errors.empty()&&
        document::serialize_body_result(actual_mesh,false,false)==
            document::serialize_body_result(expected_mesh,false,false),
        "A private packet without its live continuation prevented complete cold calculation");
    {
        kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::All);
        const auto analyzed=prepared_kernel.evaluate_history_recovering({first},prepared,private_policy);
        require(analyzed.back().calculation_errors.empty()&&analyzed.back().physical_properties_current&&
            !analyzed.back().mesh.triangles.empty()&&!analyzed.back().kernel_shape.empty(),
            "Private preparation suppressed explicit solid analysis or its complete output");
    }
    auto retained_policy=private_policy;
    retained_policy.retained_output_owners.insert(first.owner_id);
    kernel::OcctKernel retained_kernel;
    const auto retained=retained_kernel.evaluate_history_recovering({first},{},retained_policy);
    require(!retained.back().mesh.triangles.empty(),
        "Private preparation suppressed an explicitly required full output");
}
static void verify() {
    verify_private_reference_terminal(false);
    verify_private_reference_terminal(true);
    kernel::OcctKernel kernel;
    test::CircularExtrusion first{40,50},second{12,18};
    second.translation={120,0,0};
    kernel::HistoryOperation a{"cylinder-a",static_cast<kernel::ExtrusionRequest>(first)};
    kernel::HistoryOperation b{"cylinder-b",static_cast<kernel::ExtrusionRequest>(second)};
    a.body.id="body-a";b.body.id="body-b";
    kernel::HistoryOutputPolicy policy;policy.final_boundary_first=true;
    const auto calculated=kernel.evaluate_history_recovering({a,b},{},policy);
    require(calculated.size()==2&&calculated.back().calculation_errors.empty(),
        "Indexed publication fixture failed");
    const auto& result=calculated.back();
    const auto check_faces=[](const auto& geometry) {
        const auto& refs=geometry.triangle_references;
        require(refs.size()*3==geometry.triangles.size(),
            "Indexed publication changed triangle/reference correspondence");
        require(refs.indexed()&&refs.record_count()<refs.size()/4,
            "Kernel publication expanded repeated exact face records");
        std::set<std::string> owners;
        for(const auto& ref:refs) {
            require(ref.valid()&&(ref.surface||ref.contour_surface||ref.exact_surface),
                "Indexed publication lost exact native face support");
            owners.insert(ref.owner_id);
        }
        require(owners==std::set<std::string>{"cylinder-a","cylinder-b"},
            "Indexed publication changed source ownership");
    };
    check_faces(result.mesh);check_faces(result.mesh.original_references);
    const auto packet=document::serialize_body_result(result);
    const auto reopened=document::load_body_result(packet);
    require(document::serialize_body_result(reopened)==packet,
        "Indexed kernel publication changed after native packet roundtrip");
    auto edited=result;
    const auto storage=result.mesh.triangle_references.storage_identity();
    edited.mesh.triangle_references[0].display_owner_id="inspection-only";
    require(result.mesh.triangle_references.storage_identity()==storage&&
        document::serialize_body_result(result)==packet,
        "Editing one published triangle changed its source calculation");
    const auto& source=result.mesh.triangle_references;
    const auto& changed=std::as_const(edited.mesh.triangle_references);
    for(std::size_t i=1;i<source.size();++i)
        require(kernel::SameFaceReferenceRecord{}(source[i],changed[i]),
            "Editing one triangle changed another triangle's exact support");
    std::cout<<"Indexed kernel publication: two Bodies, curved exact supports, source identities, native roundtrip and detached triangle edit passed\n";
}
}
