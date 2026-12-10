void verify_body_input_output_sharing(const zima::kernel::BodyResult& sample) {
    using namespace zima;
    const auto source = document::serialize_body_result(sample);
    auto packet = source;
    packet["body_histories"] = {{"boundaries",json::object()},
        {"inputs",{{"body",source}}},{"outputs",{{"body",source}}}};
    const auto load = [&](const json& value, int mode) {
        if (mode == 0) return document::load_body_result(value);
        document::CacheStorageSharedStrings strings;
        document::CacheStorageSharedArrays arrays;
        const auto expanded = document::unpack_cache_storage(document::pack_cache_storage(
            json{{"format","zima-final-body-result-v2"},{"final",value}}),
            &strings,mode == 2 ? &arrays : nullptr);
        return document::load_body_result(expanded.at("final"),{},&strings,
            mode == 2 ? &arrays : nullptr);
    };
    // The full independent single-packet loads provide the output oracle;
    // sharing must not alter any stored geometry, metadata or reference.
    for (int mode = 0; mode != 3; ++mode) {
        auto loaded = load(packet,mode);
        const auto& input = loaded.body_inputs.at("body");
        const auto& output = loaded.body_outputs.at("body");
        require(input.shares_with(output),"Identical Body input/output was decoded twice");
        require(document::serialize_body_result(input.get()).dump() == source.dump() &&
                document::serialize_body_result(output.get()).dump() == source.dump(),
            "Shared Body snapshot changed persisted data");
        auto edited = output.get();
        edited.mesh.edges.front().color = "#abcdef";
        edited.mesh.vertices.front().x += 7;
        loaded.body_outputs["body"] = std::move(edited);
        require(document::serialize_body_result(input.get()).dump() == source.dump() &&
                !input.shares_with(loaded.body_outputs.at("body")),
            "An independent output edit mutated its shared input");

        const std::vector<std::function<void(json&)>> changes = {
            [](auto& value){value["edges"][0]["color"] = "#abcdef";},
            [](auto& value){value["face_references"][0]["instance_path"] = "/changed/occurrence";},
            [](auto& value){value["point_references"][0]["key"] = "vertex:changed";},
            [](auto& value){value["volume"] = 19.25;},
            [](auto& value){value["source_fingerprint"] = "changed-source";}
        };
        for (const auto& change : changes) {
            auto changed = packet;
            auto& out = changed["body_histories"]["outputs"]["body"];
            change(out);
            const auto separate = document::load_body_result(out);
            const auto result = load(changed,mode);
            require(!result.body_inputs.at("body").shares_with(result.body_outputs.at("body")) &&
                    document::serialize_body_result(result.body_outputs.at("body").get()).dump() ==
                        document::serialize_body_result(separate).dump(),
                "Changed output reused input geometry or reference metadata");
        }
        auto zero = packet;
        zero["body_histories"]["inputs"]["body"]["volume"] = 0.0;
        zero["body_histories"]["outputs"]["body"]["volume"] = -0.0;
        const auto sides = load(zero,mode);
        require(!sides.body_inputs.at("body").shares_with(sides.body_outputs.at("body")) &&
                !std::signbit(sides.body_inputs.at("body")->volume) &&
                std::signbit(sides.body_outputs.at("body")->volume),
            "Body sharing collapsed signed zero");

        auto fresh = packet;
        fresh["body_histories"]["inputs"]["body"]["edges"][0]["color"] = "#654321";
        fresh["body_histories"]["outputs"]["body"] = fresh["body_histories"]["inputs"]["body"];
        const auto reloaded = load(fresh,mode);
        require(reloaded.body_inputs.at("body").shares_with(reloaded.body_outputs.at("body")) &&
                reloaded.body_outputs.at("body")->mesh.edges.front().color == "#654321" &&
                input->mesh.edges.front().color == sample.mesh.edges.front().color,
            "A new source load reused another file-local snapshot");

        for (int failure = 0; failure != 3; ++failure) {
            auto invalid = packet;
            auto& out = invalid["body_histories"]["outputs"]["body"];
            if (failure == 0) out["viewer_binary_encoding"] = "invalid";
            if (failure == 1) out["edges"][0]["exact_spline"] = {{"invalid",true}};
            if (failure == 2) out["triangles_binary"] = "!";
            bool rejected = false;
            try {static_cast<void>(load(invalid,mode));}
            catch (const std::exception&) {rejected = true;}
            require(rejected,"Body sharing bypassed changed output validation");
        }
        auto without_input = packet;
        without_input["body_histories"]["inputs"] = json::object();
        require(document::serialize_body_result(load(without_input,mode).body_outputs.at("body").get()).dump() ==
                source.dump(),"Standalone Body output requires a matching input");
    }
    auto external = sample; external.volume += 4;
    kernel::BodySnapshot operand(std::move(external));
    const auto compound = document::load_body_result(packet,{{"body",operand}});
    require(compound.body_outputs.at("body").shares_with(operand),
        "Body reuse replaced an explicitly supplied compound operand");
    std::cout << "Body input/output sharing: exact packets, edits, identities, signed zero, pools and validation passed\n";
}
