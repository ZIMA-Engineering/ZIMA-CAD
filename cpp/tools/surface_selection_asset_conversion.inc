// Offline comparison oracle for the approved retained-face definition change.
// The prepared input already contains the explicitly enumerated complement of
// the old removed-face selection. Preserve its original cached geometry; this
// private oracle must pass fresh regeneration before any asset is installed.
namespace {
void prepare_surface_selection_oracle(const std::filesystem::path& source,
        const std::filesystem::path& output,const std::filesystem::path& report) {
    auto private_authored=output;private_authored+=".authored.prtz";
    if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal()||
        std::filesystem::exists(output)||std::filesystem::exists(private_authored))
        throw std::runtime_error("Surface selection conversion requires unused separate output paths");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error("Cannot read surface selection candidate");
    std::string authored,cache,section;
    for(std::size_t begin=0;begin<original.size();) {
        const auto newline=original.find('\n',begin);
        const auto end=newline==std::string::npos?original.size():newline+1;
        const auto line=original.substr(begin,end-begin);begin=end;
        if(line.starts_with("["))section=line.substr(0,line.find(']')+1);
        (section=="[CachedBodies]"?cache:authored)+=line;
    }
    if(cache.empty())throw std::runtime_error("Surface selection oracle requires original cached geometry");
    std::filesystem::create_directories(output.parent_path());
    const auto write=[](const auto& path,const auto& content) {
        std::ofstream file(path,std::ios::binary);file<<content;file.close();
        if(!file)throw std::runtime_error("Cannot write surface selection comparison file");
    };
    write(private_authored,authored);
    const auto current=zima::document::PartDocument::load(private_authored);
    const auto definition=current.serialized();
    // Hash and native readback must use the same canonical authored payload.
    // Older fixture INI files may omit fields that the current reader supplies.
    // Only the authored section is normalized; the saved geometry stays intact.
    current.save(private_authored);
    {
        std::ifstream canonical(private_authored,std::ios::binary);
        authored.assign(std::istreambuf_iterator<char>(canonical),{});
        if(!canonical&&!canonical.eof())throw std::runtime_error("Cannot read canonical surface selection definition");
        if(authored.find("[CachedBodies]")!=std::string::npos)
            throw std::runtime_error("Authored-only conversion unexpectedly wrote calculated geometry");
    }
    std::size_t count{};
    for(const auto& feature:current.history)if(feature.feature_kind==zima::document::FeatureKind::Shell&&feature.shell.thickness==0.) {
        if(feature.shell.selected_faces.empty())throw std::runtime_error("Prepared extraction has no retained faces");
        ++count;
    }
    if(!count)throw std::runtime_error("No prepared extraction definition found");
    constexpr std::string_view key="definition_fingerprint=";
    const auto at=cache.find(key);
    if(at==std::string::npos||cache.find(key,at+key.size())!=std::string::npos)
        throw std::runtime_error("Source cache has no unique definition fingerprint");
    const auto start=at+key.size();auto end=cache.find_first_of("\r\n",start);
    if(end==std::string::npos)end=cache.size();
    cache.replace(start,end-start,definition.at("calculation_definition_fingerprint").get<std::string>());
    if(!authored.empty()&&authored.back()!='\n')authored+='\n';
    write(output,authored+cache+"\n");
    std::vector<zima::kernel::BodyResult> boundaries;
    const auto restored=zima::document::PartDocument::load(output,&boundaries);
    if(restored.serialized()!=definition||boundaries.empty())throw std::runtime_error("Surface oracle lost its original native cache or authored definition");
    for(const auto& boundary:boundaries)if(!boundary.calculation_errors.empty())throw std::runtime_error("Source geometry contains calculation errors");
    std::filesystem::remove(private_authored);
    std::filesystem::create_directories(report.parent_path());
    write(report,nlohmann::json{{"surface_definitions",count},{"authored_native_readback_exact",true},
        {"retained_cache_for_comparison_only",true},{"requires_regeneration_and_geometry_comparison",true}}.dump(2)+"\n");
}
}
