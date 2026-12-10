// Explicit offline preparation for the approved Pattern definition extension.
// The retained cache is an independent comparison oracle, not a released asset.
// Normal document loading contains no legacy Pattern compatibility path.
namespace {
void prepare_pattern_asset_oracle(const std::filesystem::path& source,
        const std::filesystem::path& output,const std::filesystem::path& report) {
    auto private_authored=output;private_authored+=".authored.prtz";
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal()||
            std::filesystem::exists(output)||std::filesystem::exists(private_authored))
        throw std::runtime_error("Pattern conversion requires unused separate output paths");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error("Cannot read Pattern source");
    std::size_t additions{},definitions{};
    const auto extend=[&](auto&& self,nlohmann::json& value)->void {
        if(value.is_object()) {
            if(value.contains("source_ids")&&value.contains("pattern")&&value["pattern"].is_object()) {
                auto& pattern=value["pattern"];
                if(!pattern.contains("excluded_copies")){pattern["excluded_copies"]=nlohmann::json::array();++additions;}
                if(!pattern.contains("path")){pattern["path"]=nullptr;++additions;}
                ++definitions;
            }
            for(auto& child:value.items())self(self,child.value());
        } else if(value.is_array())for(auto& child:value)self(self,child);
    };
    std::string authored,cache,section;
    for(std::size_t begin=0;begin<original.size();) {
        const auto newline=original.find('\n',begin);
        const auto end=newline==std::string::npos?original.size():newline+1;
        auto line=original.substr(begin,end-begin);begin=end;
        if(line.starts_with("["))section=line.substr(0,line.find(']')+1);
        if(section=="[CachedBodies]"){cache+=line;continue;}
        if((section.starts_with("[Container.")&&line.starts_with("param.cpp_history="))||
                (section.starts_with("[Entity.")&&line.starts_with("param.derived_copy="))||
                (section=="[Document]"&&line.starts_with("body_history="))) {
            const auto equals=line.find('=');
            auto value=nlohmann::json::parse(line.substr(equals+1));
            const auto before=value;extend(extend,value);
            if(value!=before)line=line.substr(0,equals+1)+value.dump()+"\n";
        }
        authored+=line;
    }
    if(!additions||cache.empty())throw std::runtime_error("Expected a cached Part requiring the Pattern extension");
    std::filesystem::create_directories(output.parent_path());
    const auto write=[](const auto& path,const auto& content) {
        std::ofstream file(path,std::ios::binary);file<<content;file.close();
        if(!file)throw std::runtime_error("Cannot write Pattern conversion candidate");
    };
    write(private_authored,authored);
    const auto current=zima::document::PartDocument::load(private_authored);
    const auto definition=current.serialized();
    // Only the two semantically empty Pattern fields were added above. Retain
    // the old native BReps/references byte-for-byte for the subsequent strict
    // regenerate-format-asset comparison; do not generate its own baseline.
    constexpr std::string_view key="definition_fingerprint=";
    const auto at=cache.find(key);
    if(at==std::string::npos||cache.find(key,at+key.size())!=std::string::npos)
        throw std::runtime_error("Pattern source cache has no unique definition fingerprint");
    const auto start=at+key.size();auto end=cache.find_first_of("\r\n",start);
    if(end==std::string::npos)end=cache.size();
    cache.replace(start,end-start,definition.at("calculation_definition_fingerprint").get<std::string>());
    if(!authored.empty()&&authored.back()!='\n')authored+='\n';
    write(output,authored+cache+"\n");
    std::vector<zima::kernel::BodyResult> boundaries;
    const auto restored=zima::document::PartDocument::load(output,&boundaries);
    if(restored.serialized()!=definition||boundaries.empty())
        throw std::runtime_error("Prepared Pattern oracle changed authored data or lost its native cache");
    for(const auto& boundary:boundaries)if(!boundary.calculation_errors.empty())
        throw std::runtime_error("Pattern source already contains calculation errors");
    std::filesystem::remove(private_authored);
    std::filesystem::create_directories(report.parent_path());
    write(report,nlohmann::json{{"added_empty_fields",additions},{"pattern_definitions",definitions},
        {"authored_native_readback_exact",true},{"retained_cache_for_comparison_only",true},
        {"requires_regeneration_and_geometry_comparison",true}}.dump(2)+"\n");
}

std::string pattern_asset_contract_error(const std::vector<zima::kernel::BodyResult>& before,
        const std::vector<zima::kernel::BodyResult>& after,nlohmann::json& added_references,
        bool allow_compact_prefix_properties=false) {
    if(before.size()!=after.size())return "Pattern boundary count changed";
    auto projected=after;
    const auto key=[](const auto& reference) {
        return std::tuple{reference.owner_id,reference.semantic_key,reference.instance_path};
    };
    // Native intermediate packets retain demanded references only. The offline
    // complete-history calculation may add references at those boundaries. Keep
    // every saved reference, comparing its exact geometry below; the final
    // packet remains a strict complete comparison with no additions ignored.
    for(std::size_t i=0;i+1<before.size();++i) {
        const auto& old=before[i].mesh.original_references;
        auto& current=projected[i].mesh.original_references;
        const auto count=current.edges.size()+current.points.size()+current.axes.size()+current.triangle_references.size();
        const auto filter=[&](const auto& saved,auto& values) {
            std::set<std::tuple<std::string,std::string,std::string>> keys;
            for(const auto& item:saved)keys.insert(key(item.reference));
            std::erase_if(values,[&](const auto& item){return !keys.contains(key(item.reference));});
        };
        filter(old.edges,current.edges);filter(old.points,current.points);filter(old.axes,current.axes);
        for(const auto& point:old.points) {
            const auto found=std::ranges::find_if(current.points,[&](const auto& value){return key(value.reference)==key(point.reference);});
            if(found==current.points.end()||std::hypot(point.position.x-found->position.x,
                    point.position.y-found->position.y,point.position.z-found->position.z)>1e-7)
                return "Pattern prefix changed a retained point";
        }
        std::set<std::tuple<std::string,std::string,std::string>> faces;
        for(const auto& face:old.triangle_references)faces.insert(key(face));
        const auto triangles=current.triangles;const auto references=current.triangle_references;
        current.triangles.clear();current.triangle_references.clear();
        for(std::size_t triangle=0;triangle<references.size();++triangle)if(faces.contains(key(references[triangle]))) {
            if(triangle*3+2>=triangles.size())return "Pattern prefix has an invalid face packet";
            current.triangle_references.push_back(references[triangle]);
            for(std::size_t corner=0;corner<3;++corner)current.triangles.push_back(triangles[triangle*3+corner]);
        }
        added_references.push_back(count-current.edges.size()-current.points.size()-current.axes.size()-current.triangle_references.size());
    }
    return format_migration_calculated_contract_error(before,projected,false,allow_compact_prefix_properties);
}

// Final-first caches can contain an entirely deferred intermediate packet.
// Its default scalar zero is not an independently measured empty solid. This
// predicate does not apply to a saved BRep, mesh, positive properties or the
// final result. Callers must also prove the native final-cache encoding.
bool additive_deferred_material_packet(const zima::kernel::BodyResult& body) {
    return body.kernel_shape.empty()&&body.kernel_compound_bodies.empty()&&
        body.kernel_placements.empty()&&body.kernel_faces.empty()&&
        body.kernel_edges.empty()&&body.kernel_vertices.empty()&&
        body.mesh.vertices.empty()&&body.mesh.triangles.empty()&&
        body.mesh.triangle_references.empty()&&body.mesh.edges.empty()&&
        body.mesh.points.empty()&&body.mesh.axes.empty()&&
        body.body_inputs.empty()&&body.body_outputs.empty()&&body.body_boundaries.empty()&&
        body.volume==0&&body.surface_area==0&&!body.volume_integrals&&
        !body.surface_centroid&&!body.solid_present&&body.calculation_errors.empty();
}

void verify_pattern_prefix_comparison() {
    using namespace zima::kernel;
    BodyResult body;body.volume=10;body.surface_area=20;
    ViewerEdge edge;edge.reference={"source","edge"};edge.points={{0,0,0},{1,0,0}};
    ViewerPoint point;point.reference={"source","vertex"};point.position={0,0,0};
    body.mesh.original_references.edges.push_back(edge);body.mesh.original_references.points.push_back(point);
    const std::vector<BodyResult> baseline{body,body};
    const auto equal=[&](const auto& candidate) {
        nlohmann::json additions=nlohmann::json::array();
        return pattern_asset_contract_error(baseline,candidate,additions).empty();
    };
    auto extra=baseline;edge.reference.semantic_key="extra";
    extra[0].mesh.original_references.edges.push_back(edge);
    if(!equal(extra))throw std::runtime_error("Pattern audit rejected additional intermediate references");
    auto changed=extra;changed[0].mesh.original_references.edges.front().points.back().x=2;
    if(equal(changed))throw std::runtime_error("Pattern audit missed changed retained curve");
    changed=extra;changed[0].mesh.original_references.points.front().position.x=.1;
    if(equal(changed))throw std::runtime_error("Pattern audit missed changed retained point");
    changed=extra;changed[0].mesh.original_references.edges.erase(changed[0].mesh.original_references.edges.begin());
    if(equal(changed))throw std::runtime_error("Pattern audit missed removed retained reference");
    changed=extra;changed.back().mesh.original_references.edges.push_back(edge);
    if(equal(changed))throw std::runtime_error("Pattern audit ignored a final geometry change");
    changed=extra;changed[0].volume+=1;
    if(equal(changed))throw std::runtime_error("Pattern audit missed changed intermediate mass");
    // Missing intermediate material is explicitly distinct from known mass.
    auto deferred=baseline;deferred[0]=BodyResult{};
    if(!additive_deferred_material_packet(deferred[0]))throw std::runtime_error("Deferred packet was not recognized");
    deferred[0].physical_properties_current=false;
    nlohmann::json additions=nlohmann::json::array();
    if(!pattern_asset_contract_error(deferred,baseline,additions,true).empty())
        throw std::runtime_error("Additive audit treated omitted prefix mass as measured zero");
    changed=baseline;changed.back().volume+=1;additions=nlohmann::json::array();
    if(pattern_asset_contract_error(deferred,changed,additions,true).empty())
        throw std::runtime_error("Additive audit ignored changed final mass");
    auto known=BodyResult{};known.volume=1;
    if(additive_deferred_material_packet(known))throw std::runtime_error("Known mass was classified as omitted");
    known=BodyResult{};known.mesh.vertices.push_back({0,0,0});
    if(additive_deferred_material_packet(known))throw std::runtime_error("Saved material was classified as omitted");
}
}
