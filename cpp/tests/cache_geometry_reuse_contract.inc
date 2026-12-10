void verify_deferred_geometry_equivalence() {
    auto poles = json::array();
    auto knots = json::array();
    for (int i = 0; i != 128; ++i) {
        poles.push_back(json::array({i * .125, i * -.25, i * .0625}));
        knots.push_back(i * .125);
    }
    json spline = {{"degree",3},{"poles",poles},{"knots",knots},
        {"weights",std::vector<double>(128,1.)}};
    json surface = {{"domain",json::array({-0.,1.,0.,1.})},
        {"origin",json::array({0.,0.,0.})},{"reversed",false},
        {"support",{{"kind",6},{"generator",{{"spline",spline}}}}},
        {"trims",json::array({json::array({spline,spline})})}};
    auto repeated = json::array({surface,surface,spline,spline});
    // Unlike data intentionally keep the sampled first/middle/last values.
    // More than four collisions must fall back without changing any bytes.
    for (int i = 0; i != 9; ++i) {
        auto changed = surface;
        changed["trims"][0][0]["poles"][17][2] = 100. + i;
        repeated.push_back(changed);
        repeated.push_back(changed);
    }
    auto changed = surface;
    changed["domain"][0] = 0.;
    repeated.push_back(changed);
    changed = surface;
    changed["reversed"] = true;
    repeated.push_back(changed);
    changed = surface;
    changed["support"]["generator"]["spline"]["weights"][17] = .125;
    repeated.push_back(changed);
    repeated.push_back(json{{"unrelated",std::string(8192,'x')}});
    repeated.push_back(surface);
    const auto expected = copying_pack(repeated).dump();
    zima::document::CacheStorageSources sources;
    auto handles = json::array();
    for (const auto& value : repeated) {
        auto source = std::make_shared<const json>(value);
        handles.push_back(sources.add(source,[source] { return *source; }));
    }
    const auto packed = zima::document::pack_cache_storage(std::move(handles),&sources);
    require(raw_storage(packed).dump() == expected,
        "Exact geometry reuse changed block bytes, order, trim, weight or signed zero");
    auto owned = repeated;
    require(zima::document::pack_cache_storage(std::move(owned)).dump() == packed.dump(),
        "Exact geometry reuse depends on source ownership");
    check_readers(packed);
    const auto rejects = [](const json& value) {
        for (int consume = 0; consume != 2; ++consume) {
            bool rejected = false;
            try {
                auto input = value;
                if (consume) static_cast<void>(zima::document::pack_cache_storage(std::move(input)));
                else static_cast<void>(zima::document::pack_cache_storage(input));
            } catch (const std::exception&) { rejected = true; }
            require(rejected,"Geometry reuse bypassed native data validation");
        }
    };
    changed = surface;
    changed["trims"][0][0]["poles"][17] = json{{"$zima_cache",0}};
    rejects(json::array({surface,changed}));
    const auto rejects_deferred = [&](json invalid, bool deep = false, bool nested = false) {
        zima::document::CacheStorageSources inputs;
        auto original = std::make_shared<const json>(surface);
        auto first = inputs.add(original,[original] { return *original; });
        auto values = json::array();
        if (nested) {
            auto coordinate = std::make_shared<const json>(surface["trims"][0][0]["poles"][17][2]);
            auto token = inputs.add(coordinate,[coordinate] { return *coordinate; });
            values.push_back(token);
            invalid["trims"][0][0]["poles"][17][2] = token;
        }
        auto other = std::make_shared<const json>(std::move(invalid));
        auto second = inputs.add(other,[other] { return *other; });
        values.push_back(first);
        if (deep) for (int i = 0; i != 253; ++i) second = json::array({std::move(second)});
        values.push_back(std::move(second));
        bool rejected = false;
        try { static_cast<void>(zima::document::pack_cache_storage(std::move(values),&inputs)); }
        catch (const std::exception&) { rejected = true; }
        require(rejected,"Equivalent deferred geometry bypassed validation");
    };
    rejects_deferred(changed);
    rejects_deferred(surface,true);
    rejects_deferred(surface,false,true);
    changed = surface;
    changed["trims"][0][0]["poles"][17] = std::string(5000,'x') + char(0xff);
    rejects(json::array({surface,changed}));
    rejects_deferred(changed);
    changed = surface;
    for (int depth = 0; depth != 253; ++depth) changed = json::array({std::move(changed)});
    rejects(json::array({surface,changed}));
    std::cout << "Exact geometry encoding reuse: independent block oracle, collisions, trims, sides and validation passed\n";
}
