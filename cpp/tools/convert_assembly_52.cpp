// Explicit offline, copy-only schema conversion. Never linked into the product
// loader. Source files are read-only; existing destinations are rejected.
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>

using Json=nlohmann::json;
namespace {
struct Source {std::string text;Json root;std::size_t position,end;};
Source read_source(const std::filesystem::path& path) {
    std::ifstream input(zima::document::native_file_io_path(path));if(!input)throw std::runtime_error("Cannot open source Assembly");
    std::ostringstream bytes;bytes<<input.rdbuf();if(input.bad())throw std::runtime_error("Cannot read source Assembly");
    auto text=bytes.str();const std::string key="param.cpp_assembly=";const auto position=text.find(key);
    if(position==std::string::npos||text.find(key,position+key.size())!=std::string::npos)
        throw std::invalid_argument("Expected one native Assembly root");
    const auto end=text.find('\n',position);
    auto root=zima::document::unpack_cache_storage(Json::parse(text.substr(position+key.size(),end-position-key.size())));
    return {std::move(text),std::move(root),position,end};
}
void remove_added_schema(Json& root) {
    if(root.at("format_version")!=53||!root.at("mechanisms").empty())throw std::invalid_argument("Expected an unedited converted copy");
    root["format_version"]=52;root.erase("mechanisms");
    for(auto& c:root.at("components"))for(auto& r:c.at("placement_references"))r.erase("id");
    for(auto& member:root.at("family").at("evaluated"))remove_added_schema(member);
}
void convert(Json& root,std::map<std::pair<std::string,std::size_t>,std::string>& ids) {
    if(root.at("format")!="zima-cad-cpp"||root.at("type")!="assembly"||root.at("format_version")!=52)
        throw std::invalid_argument("Conversion accepts only Assembly schema 52; source schema is "+root.at("format_version").dump());
    if(root.contains("mechanisms"))throw std::invalid_argument("Unexpected mechanism data in schema 52");
    for(auto& c:root.at("components")) {
        std::size_t row=0;
        for(auto& r:c.at("placement_references")) {
            if(r.contains("id"))throw std::invalid_argument("Unexpected placement row identity in schema 52");
            const auto key=std::pair{c.at("occurrence_id").get<std::string>(),row++};
            auto [entry,inserted]=ids.try_emplace(key);if(inserted)entry->second=zima::kernel::make_stable_id();
            r["id"]=entry->second;
        }
    }
    for(auto& member:root.at("family").at("evaluated"))convert(member,ids);
    root["format_version"]=53;root["mechanisms"]=Json::array();
}
void rebase(Json& root,const std::filesystem::path& source,const std::filesystem::path& target) {
    for(auto& c:root.at("components")) {
        auto path=std::filesystem::u8path(c.at("source_path").get<std::string>());if(path.empty())continue;
        if(path.is_relative())path=source.parent_path()/path;path=path.lexically_normal();
        const auto relative=path.lexically_relative(target.parent_path());
        c["source_path"]=zima::document::path_to_utf8(relative.empty()?path:relative);
    }
    for(auto& member:root.at("family").at("evaluated"))rebase(member,source,target);
}
}
int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string(argv[1])=="--inspect") {
            const auto source=read_source(std::filesystem::u8path(argv[2]));
            Json report{{"schema",source.root.at("format_version")},{"document_id",source.root.at("document_id")},{"sources",Json::array()}};
            for(const auto& c:source.root.at("components"))report["sources"].push_back({{"path",c.at("source_path")},{"kind",c.at("source_kind")}});
            std::cout<<report.dump(2)<<'\n';return 0;
        }
        if(argc==3&&std::string(argv[1])=="--verify") {
            const auto before=zima::kernel::body_calculation_count.load();
            const auto model=zima::assembly::AssemblyDocument::load(std::filesystem::u8path(argv[2]));
            for(const auto& c:model.components)if(c.source_missing)throw std::runtime_error("Converted Assembly has an unavailable source");
            const auto scene=model.build_scene();
            if(before!=zima::kernel::body_calculation_count.load())throw std::runtime_error("Opening the copy calculated bodies");
            std::cout<<"Native copy reopened with "<<model.components.size()<<" components, "<<scene.triangles.size()/3<<" displayed triangles and zero body calculations\n";return 0;
        }
        if(argc==4&&std::string(argv[1])=="--compare") {
            const auto source=std::filesystem::absolute(std::filesystem::u8path(argv[2])).lexically_normal();
            const auto output=std::filesystem::absolute(std::filesystem::u8path(argv[3])).lexically_normal();
            auto original=read_source(source).root;auto copy=read_source(output).root;
            static_cast<void>(zima::assembly::AssemblyDocument::from_serialized(copy));
            remove_added_schema(copy);rebase(original,source,source);rebase(copy,output,source);
            if(!zima::document::same_cache_value(original,copy))throw std::runtime_error("Conversion changed data outside the approved schema fields and path rebase");
            std::cout<<"Exact native packet equivalence passed, excluding only added schema fields and dependency path rebase\n";return 0;
        }
        if(argc!=3)throw std::invalid_argument("Usage: zima_convert_assembly_52 SOURCE.asmz NEW_COPY.asmz");
        const auto source=std::filesystem::absolute(std::filesystem::u8path(argv[1])).lexically_normal();
        const auto output=std::filesystem::absolute(std::filesystem::u8path(argv[2])).lexically_normal();
        if(source==output||std::filesystem::exists(output))throw std::invalid_argument("Destination must be a new independent copy");
        auto packet=read_source(source);auto& root=packet.root;
        std::map<std::pair<std::string,std::size_t>,std::string> ids;convert(root,ids);
        rebase(root,source,output);
        const auto document=zima::assembly::AssemblyDocument::from_serialized(root);
        if(!output.parent_path().empty())std::filesystem::create_directories(output.parent_path());
        // Change only the root packet: preserve other INI sections verbatim.
        const auto replacement=zima::document::pack_cache_storage(root).dump();
        std::ofstream converted(zima::document::native_file_io_path(output),std::ios::binary);
        if(!converted)throw std::runtime_error("Cannot create converted copy");
        converted<<packet.text.substr(0,packet.position+std::string("param.cpp_assembly=").size())<<replacement;
        if(packet.end!=std::string::npos)converted<<packet.text.substr(packet.end);
        converted.close();if(!converted)throw std::runtime_error("Cannot write converted copy");
        const auto reopened=zima::assembly::AssemblyDocument::load(output,{},false);
        if(reopened.document_id!=document.document_id||reopened.components.size()!=document.components.size())
            throw std::runtime_error("Converted copy did not reopen with the original identity");
        std::cout<<"Converted copy; "<<ids.size()<<" stable placement-row IDs; source unchanged: "<<source.string()<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
