void verify_deferred_cache_sources(const zima::kernel::BodyResult& sample) {
    using namespace zima;
    auto geometry = std::make_shared<kernel::ExactSurfaceGeometry>();
    auto support = std::make_shared<kernel::ExactSurface>();
    support->kind = kernel::ExactSurface::Kind::Cylinder;
    support->radius = 8.;
    geometry->support = support;
    geometry->origin.x = -0.;
    const std::vector<kernel::Vec3> corners{{0,0,0},{1,0,0},{1,1,0},{0,1,0}};
    std::vector<kernel::BSplineGeometry> loop;
    for (std::size_t i = 0; i != 4; ++i) {
        kernel::BSplineGeometry curve;
        curve.degree = 1; curve.poles = {corners[i],corners[(i + 1) % 4]};
        curve.knots = {0,0,1,1}; curve.weights = {1,1}; loop.push_back(curve);
    }
    geometry->trim_loops.push_back(loop);
    geometry->validate();
    {
        // Exercise the real load path: equal immutable sources have different
        // addresses. Probe every serialized scalar of all support/generator
        // kinds, with independent expanded-byte/block-order oracles.
        std::vector<std::shared_ptr<const kernel::ExactSurfaceGeometry>> variants;
        for(int kind=0;kind<=static_cast<int>(kernel::ExactSurface::Kind::Offset);++kind) {
            const auto generators=kind==static_cast<int>(kernel::ExactSurface::Kind::Extrusion)||
                kind==static_cast<int>(kernel::ExactSurface::Kind::Revolution)?7:1;
            for(int generator=0;generator<generators;++generator) {
                auto s=std::make_shared<kernel::ExactSurface>(*support);
                s->kind=static_cast<kernel::ExactSurface::Kind>(kind);
                s->minor_radius=2.;s->semi_angle=.2;s->offset=.4;
                if(s->kind==kernel::ExactSurface::Kind::Spline) {
                    s->u_count=s->v_count=2;s->u_knots=s->v_knots={0,0,1,1};
                    s->poles={{0,0,0},{0,1,0},{1,0,0},{1,1,1}};s->weights={1,1,1,1};
                }
                if(generators>1) {
                    auto curve=std::make_shared<kernel::ExactSurfaceGenerator>();
                    curve->kind=static_cast<kernel::ExactSurfaceGenerator::Kind>(generator);
                    curve->radius=2.;curve->minor_radius=1.;curve->offset=.3;curve->spline=loop[0];
                    if(curve->kind==kernel::ExactSurfaceGenerator::Kind::Offset) {
                        auto basis=std::make_shared<kernel::ExactSurfaceGenerator>(*curve);
                        basis->kind=kernel::ExactSurfaceGenerator::Kind::Spline;curve->basis=basis;
                    }
                    s->generator=curve;
                }
                if(s->kind==kernel::ExactSurface::Kind::Offset)s->basis=support;
                auto value=std::make_shared<kernel::ExactSurfaceGeometry>(*geometry);value->support=s;
                value->validate();
                variants.push_back(kernel::exact_surface_from_json(kernel::exact_surface_json(*value)));
            }
        }
        std::size_t changed_fields=0,invalid_edits=0;
        for(const auto& value:variants) {
            const auto baseline=kernel::exact_surface_json(*value);
            document::CacheStorageSources equal;
            auto a=equal.add_exact_surface(value);
            auto b=equal.add_exact_surface(kernel::exact_surface_from_json(baseline));
            require(a==b&&equal.size()==1,"Equal loaded surfaces repeated JSON conversion");
            auto input=json::array({b,a,json::array({a,b})});
            const auto expanded=json::array({baseline,baseline,json::array({baseline,baseline})});
            const auto packed=document::pack_cache_storage(std::move(input),&equal);
            require(packed.dump()==document::pack_cache_storage(expanded).dump()&&
                    raw_storage(packed).at("values")==copying_pack(expanded).at("values"),
                "Typed surface sharing changed complete native bytes/order");
            std::vector<json::json_pointer> leaves;
            std::function<void(const json&,std::string)> collect=[&](const json& node,std::string path) {
                if(node.is_object())for(const auto& item:node.items())collect(item.value(),path+"/"+item.key());
                else if(node.is_array())for(std::size_t i=0;i<node.size();++i)collect(node[i],path+"/"+std::to_string(i));
                else leaves.emplace_back(path);
            };
            collect(baseline,"");
            for(const auto& path:leaves) {
                auto changed=baseline;auto& leaf=changed.at(path);
                if(leaf.is_boolean())leaf=!leaf.get<bool>();
                else if(leaf.is_number_float()) {
                    const auto n=leaf.get<double>();
                    leaf=n==0.?std::copysign(0.,std::signbit(n)?1.:-1.):std::nextafter(n,INFINITY);
                } else if(leaf.is_number_unsigned())leaf=leaf.get<std::uint64_t>()+1;
                else if(leaf.is_number_integer())leaf=leaf.get<std::int64_t>()+1;
                else continue;
                std::shared_ptr<const kernel::ExactSurfaceGeometry> different;
                try {different=kernel::exact_surface_from_json(changed);}
                catch(const std::exception&) {++invalid_edits;continue;}
                const auto actual_definition=kernel::exact_surface_json(*different);
                if(document::same_cache_value(baseline,actual_definition))continue;
                document::CacheStorageSources pair;
                auto first=pair.add_exact_surface(value),second=pair.add_exact_surface(different);
                require(first!=second,"Typed equality ignored a changed stored surface field");
                const auto expected=json::array({baseline,actual_definition,baseline});
                require(document::pack_cache_storage(json::array({first,second,first}),&pair).dump()==
                        document::pack_cache_storage(expected).dump(),
                    "Changed support/frame/trim field was replaced by cached geometry");
                ++changed_fields;
            }
        }
        require(changed_fields>1500&&invalid_edits>0,"Typed equality matrix missed geometry fields");
        auto invalid=std::make_shared<kernel::ExactSurfaceGeometry>(*geometry);
        invalid->trim_loops[0][0].weights[0]=-1.;
        document::CacheStorageSources invalid_sources;
        static_cast<void>(invalid_sources.add_exact_surface(geometry));
        const auto token=invalid_sources.add_exact_surface(invalid);
        bool rejected=false;
        try {static_cast<void>(document::pack_cache_storage(json(token),&invalid_sources));}
        catch(const std::exception&) {rejected=true;}
        require(rejected,"Typed surface reuse bypassed exact geometry validation");
        std::cout<<"Typed cache surfaces: "<<variants.size()<<" support/generator variants, "
            <<changed_fields<<" changed scalar fields, "<<invalid_edits<<" invalid scalar edits passed\n";
    }
    auto body = sample;
    for (auto& face : body.mesh.triangle_references) face.exact_surface = geometry;
    for (auto& face : body.mesh.edges.front().edge_treatment_side_references)
        face.exact_surface = geometry;
    auto changed_geometry = std::make_shared<kernel::ExactSurfaceGeometry>(*geometry);
    changed_geometry->reversed = true; changed_geometry->origin.x = 0.;
    auto changed = body;
    for (auto& face : changed.mesh.triangle_references) face.exact_surface = changed_geometry;
    kernel::BodyResult whole;
    whole.body_boundaries["body"] = {body,changed,body,changed,body,changed,body,changed,body,changed};
    whole.body_inputs["body"] = body; whole.body_outputs["body"] = changed;
    const auto expanded = document::serialize_body_result(whole);
    const auto expected = document::pack_cache_storage(expanded);
    document::CacheStorageSources sources;
    auto deferred = document::serialize_body_result(whole,true,true,nullptr,true,&sources);
    require(sources.size() == 3,"Native exact surfaces or archive were copied before cache packing");
    const auto actual = document::pack_cache_storage(std::move(deferred),&sources);
    require(actual.dump() == expected.dump(),
        "Deferred native surfaces changed complete block bytes or order");
    const auto restored = document::unpack_cache_storage(actual);
    require(restored.dump() == expanded.dump(),"Deferred surface changed trims, side or signed zero");
    require(document::serialize_body_result(document::load_body_result(restored)).dump() == expanded.dump(),
        "Deferred surface failed native Body reopening");
    check_readers(actual);
    require(document::serialize_body_result(whole).dump() == expanded.dump(),
        "Deferred serialization changed immutable model inputs");

    document::CacheStorageSources scalars;
    auto first = std::make_shared<const json>(json{{"data",std::string(8192,'x')},{"zero",-0.}});
    auto second = std::make_shared<const json>(17.25);
    int calls = 0;
    // Register in reverse order, then visit both at different depths/order.
    // Registration order must not become native block order.
    auto b = scalars.add(second,[&calls,second] { ++calls; return *second; });
    auto a = scalars.add(first,[&calls,first] { ++calls; return *first; });
    auto again = scalars.add(first,[]()->json { throw std::runtime_error("Repeated source factory"); });
    auto root = json::array({a,b,json::array({again,b})});
    const auto values = json::array({*first,*second,json::array({*first,*second})});
    require(document::pack_cache_storage(std::move(root),&scalars).dump() ==
            document::pack_cache_storage(values).dump() && calls == 2,
        "Deferred source was repeated or changed scalar/block encoding");
    {
        document::CacheStorageSources bodies;
        auto copy = std::make_shared<const json>(*first);
        int first_calls = 0, copy_calls = 0;
        auto x = bodies.add(first,[&first_calls,first] { ++first_calls; return *first; });
        auto y = bodies.add(copy,[&copy_calls,copy] { ++copy_calls; return *copy; });
        const auto packet = [](const json& surface) {
            return json{{"source_fingerprint","same"},{"viewer_binary_encoding","v2"},
                {"kernel_shape",std::string(8192,'B')},{"original_references",surface}};
        };
        auto candidate = json::array({packet(x),packet(y),y});
        const auto baseline = json::array({packet(*first),packet(*copy),*copy});
        require(document::pack_cache_storage(std::move(candidate),&bodies).dump() ==
                document::pack_cache_storage(baseline).dump() && first_calls == 1 && copy_calls == 1,
            "Speculative Body equality repeated a deferred conversion");
    }
    const auto rejects = [](auto&& operation) {
        bool rejected = false;
        try { operation(); } catch (const std::exception&) { rejected = true; }
        require(rejected,"Transient source bypassed cache validation");
    };
    rejects([&] { static_cast<void>(document::pack_cache_storage(json(a))); });
    auto dangling = a; dangling.get_binary()[0] = 100;
    rejects([&] { static_cast<void>(document::pack_cache_storage(json(dangling),&scalars)); });
    auto deep = a;
    for (int i = 0; i != 256; ++i) deep = json::array({std::move(deep)});
    auto depth_root = json::array({a,deep});
    rejects([&] { static_cast<void>(document::pack_cache_storage(std::move(depth_root),&scalars)); });
    for (const auto& invalid : {json{{"$zima_cache",0}},json(std::string(5000,'x') + char(0xff)),a}) {
        document::CacheStorageSources broken;
        auto identity = std::make_shared<const json>(invalid);
        auto token = broken.add(identity,[identity] { return *identity; });
        rejects([&] { static_cast<void>(document::pack_cache_storage(std::move(token),&broken)); });
    }
    std::cout << "Deferred cache inputs: native trims/sides, parallel registration, byte order, one serialization and validation passed\n";
}
