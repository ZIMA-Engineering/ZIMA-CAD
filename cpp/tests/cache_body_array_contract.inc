void verify_body_array_sharing(zima::kernel::BodyResult sample) {
    using namespace zima;
    for(int index=0;index<24;++index) {
        auto edge=sample.mesh.edges.front();
        edge.reference.semantic_key+="-"+std::to_string(index);
        sample.mesh.edges.push_back(std::move(edge));
    }
    auto packet_body=sample;
    packet_body.body_inputs["body"]=sample;
    packet_body.body_outputs["body"]=sample;
    packet_body.body_boundaries["body"]=std::vector<kernel::BodyResult>{sample,sample};
    const auto packet=document::serialize_body_result(packet_body);
    const json cache={{"format","zima-final-body-result-v2"},{"operation_count",1},{"final",packet}};
    check_readers(document::pack_cache_storage(cache));
    const auto load=[&](const json& definition,bool expect_shared) {
        document::CacheStorageSharedStrings strings;
        document::CacheStorageSharedArrays arrays;
        const auto root=document::unpack_cache_storage(
            document::pack_cache_storage(definition),&strings,&arrays);
        require(std::ranges::any_of(arrays,[](const auto& value){return bool(value);})==expect_shared,
            "Body arrays were not shared at declared schema locations");
        auto result=document::load_body_result(root.at("final"),{},&strings,&arrays);
        const auto baseline=document::load_body_result(definition.at("final"));
        require(document::serialize_body_result(result).dump()==document::serialize_body_result(baseline).dump(),
            "Shared arrays changed exact Body/history data");
        // The parsing pool must not become mutable model storage. Its destruction
        // is followed by ordinary independent edits to the returned typed data.
        return result;
    };
    auto loaded=load(cache,true);
    loaded.mesh.edges.front().points.front().x+=7;
    require(document::serialize_body_result(loaded.body_inputs.at("body").get()).dump()==
            document::serialize_body_result(sample).dump(),
        "Editing a loaded Body changed another history consumer");
    auto changed=cache;
    changed["final"]["edges"][0]["color"]="#654321";
    const auto fresh=load(changed,true);
    require(fresh.mesh.edges.front().color=="#654321"&&
            fresh.body_outputs.at("body")->mesh.edges.front().color==sample.mesh.edges.front().color,
        "Changed source arrays reused another packet's appearance");

    // Unknown consumers of an otherwise shareable array force ordinary expansion.
    auto mixed=cache;mixed["outside_body_schema"]=packet.at("edges");
    document::CacheStorageSharedStrings strings;document::CacheStorageSharedArrays arrays;
    const auto mixed_root=document::unpack_cache_storage(document::pack_cache_storage(mixed),&strings,&arrays);
    require(mixed_root.at("outside_body_schema").is_array()&&mixed_root.at("final").at("edges").is_array(),
        "Unknown cache consumer received an unresolved shared array");
    check_readers(document::pack_cache_storage(mixed));
    auto shared_parent=cache;shared_parent["outside_body_schema"]=packet;
    document::CacheStorageSharedStrings parent_strings;
    document::CacheStorageSharedArrays parent_arrays;
    const auto parent_root=document::unpack_cache_storage(document::pack_cache_storage(shared_parent),
        &parent_strings,&parent_arrays);
    require(parent_root.at("outside_body_schema").at("edges").is_array()&&
            parent_root.at("final").at("edges").is_array(),
        "Shared parent concealed an unknown array consumer");
    check_readers(document::pack_cache_storage(shared_parent));

    // Exercise every declared recursive packet route with a shared parent and
    // repeated array, independently of optional typed-continuation validation.
    auto nested=cache;
    nested["final"]["measurement_sources"]=json::array({packet,packet});
    nested["final"]["solid_state_reference_views"]={{"body",packet.at("original_references")}};
    nested["final"]["incremental_history"]={{"algorithm","probe"},{"frames",json::array({
        {{"native",packet},{"references",packet.at("original_references")},
         {"originals",json::array({packet})},
         {"copy",{{"operand",packet},{"caps",packet},{"solid",packet}}}}
    })}};
    check_readers(document::pack_cache_storage(nested));
    for(int depth:{0,1,2,16,128,250,255,256,257}) {
        auto deep=cache;
        for(int index=0;index<depth;++index)
            deep["final"]={{"body_histories",{{"outputs",{{"child",std::move(deep["final"])}}}}}};
        check_readers(json{{"format","zima-shared-cache-v1"},
            {"values",json::array()},{"root",std::move(deep)}});
    }
    const auto rejects=[&](const json& value,bool pooled) {
        try {
            if(pooled) {
                document::CacheStorageSharedStrings strings;
                document::CacheStorageSharedArrays arrays;
                const auto decoded=document::unpack_cache_storage(
                    document::pack_cache_storage(value),&strings,&arrays);
                static_cast<void>(document::load_body_result(decoded.at("final"),{},&strings,&arrays));
            } else static_cast<void>(document::load_body_result(value.at("final")));
        }catch(const std::exception&){return true;}
        return false;
    };
    auto invalid=cache;invalid["final"]["edges"][0]["exact_spline"]={{"invalid",true}};
    require(rejects(invalid,false)&&rejects(invalid,true),"Shared array bypassed exact-curve validation");
    for(const json reference:{json{{"$zima_cache",std::size_t(0)}},json{{"$zima_cache",-1}},
            json{{"$zima_cache",0.0}},json{{"$zima_cache",std::size_t(0)},{"extra",1}}}) {
        bool rejected=false;
        try{static_cast<void>(document::resolve_cache_array(reference,nullptr));}
        catch(const std::exception&){rejected=true;}
        require(rejected,"Invalid retained-array identity was accepted");
    }
    std::cout<<"Body array sharing: exact schema, fallback, history, source edits, depth and validation passed\n";
}
