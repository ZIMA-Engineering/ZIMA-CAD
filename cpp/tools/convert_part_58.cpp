// Explicit offline, copy-only preparation for the approved flexibility schema.
// Never linked into the product loader. Factory publication additionally requires
// regeneration, native readback and the domain-specific insertion GUI checks.
#include <zima/document/part_document.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <set>
#include <tuple>
#include <cmath>
#include <algorithm>

namespace {
using namespace zima;
using Json=nlohmann::json;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::string read(const std::filesystem::path& path) {
    std::ifstream stream(document::native_file_io_path(path),std::ios::binary);
    require(bool(stream),"Cannot open native source");
    std::ostringstream bytes;bytes<<stream.rdbuf();require(!stream.bad(),"Cannot read native source");return bytes.str();
}
void write(const std::filesystem::path& path,const std::string& bytes) {
    std::ofstream stream(document::native_file_io_path(path),std::ios::binary);
    stream.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));stream.close();
    require(bool(stream),"Cannot write independent native copy");
}
struct Converter {
    bool recalculate{};
    kernel::OcctKernel engine;
    std::size_t nested_parts{};
    Json evidence=Json::array();
    std::vector<kernel::BodyResult> calculate(const document::PartDocument& part,
            const std::vector<kernel::BodyResult>& previous) {
        if(!recalculate)return previous;
        auto current=engine.evaluate_history(part.kernel_operations());
        for(const auto& boundary:current)require(boundary.calculation_errors.empty(),"Regeneration contains an unresolved feature");
        Json check{{"document_id",part.document_id},{"boundaries",current.size()},{"calculation_errors",0}};
        if(!previous.empty()) {
            require(current.size()==previous.size(),"Regeneration changed the history boundary count");
            const auto identities=[](const kernel::BodyResult& body) {
                std::set<std::tuple<int,std::string,std::string,std::string>> keys;
                for(const auto& b:body.kernel_faces)keys.emplace(0,b.reference.owner_id,b.reference.semantic_key,b.reference.instance_path);
                for(const auto& b:body.kernel_edges)keys.emplace(1,b.reference.owner_id,b.reference.semantic_key,b.reference.instance_path);
                for(const auto& b:body.kernel_vertices)keys.emplace(2,b.reference.owner_id,b.reference.semantic_key,b.reference.instance_path);
                return keys;
            };
            const auto& a=previous.back();const auto& b=current.back();
            require(identities(a)==identities(b),"Regeneration changed final native reference identities");
            const auto close=[](double x,double y){return std::isfinite(x)&&std::isfinite(y)&&std::abs(x-y)<=1e-8*std::max({1.,std::abs(x),std::abs(y)});};
            if(a.physical_properties_current) {
                require(b.physical_properties_current&&close(a.volume,b.volume)&&close(a.surface_area,b.surface_area),"Regeneration changed final physical geometry");
            }
            check["reference_identities_unchanged"]=true;
            check["previous_volume"]=a.volume;check["volume"]=b.volume;
            check["previous_surface_area"]=a.surface_area;check["surface_area"]=b.surface_area;
            const auto before=document::serialize_body_result(a),after=document::serialize_body_result(b);
            check["exact_final_packet_unchanged"]=document::same_cache_value(before,after);
            check["changed_final_fields"]=Json::array();
            for(const auto& [key,value]:before.items())
                if(!after.contains(key)||!document::same_cache_value(value,after.at(key)))check["changed_final_fields"].push_back(key);
            for(const auto& [key,value]:after.items())if(!before.contains(key))check["changed_final_fields"].push_back(key);
        }
        evidence.push_back(std::move(check));return current;
    }
    void nested_history(Json& row) {
        if(row.value("type","")=="sheet_form") {
            auto& field=row.at("sheet_form").at("definition");
            auto embedded=Json::parse(field.get<std::string>());convert_part(embedded);field=embedded.dump();
        }
    }
    void convert_family(Json& family) {for(auto& packet:family.at("evaluated"))convert_part(packet);}
    void convert_part(Json& root) {
        require(root.at("format")=="zima-cad-cpp"&&root.at("type")=="part"&&root.at("format_version")==81&&!root.contains("flexibility"),"Embedded Part must use schema 81");
        ++nested_parts;convert_family(root.at("family"));for(auto& row:root.at("history"))nested_history(row);
        auto cache=std::move(root.at("calculated_boundaries"));root["calculated_boundaries"]=Json::array();
        root["format_version"]=82;root["flexibility"]=Json::array();
        const auto definition=document::PartDocument::from_serialized(root).serialized();
        root["calculation_definition_fingerprint"]=definition.at("calculation_definition_fingerprint");
        root["calculated_boundaries"]=std::move(cache);
        std::vector<kernel::BodyResult> previous;const auto part=document::PartDocument::from_serialized(root,&previous);
        const auto nominal=part.serialized();auto current=calculate(part,previous);root=part.serialized(current);
        require(document::PartDocument::from_serialized(root).serialized()==nominal,"Embedded Part conversion changed its authored definition");
    }
    std::pair<std::string,std::string> prepare(const std::string& original) {
        std::istringstream input(original);std::ostringstream pending,cache;
        std::string line,section;bool version=false,family=false;
        while(std::getline(input,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(!line.empty()&&line.front()=='[')section=line;
            if(section=="[CachedBodies]"){cache<<line<<'\n';continue;}
            const auto separator=line.find('=');
            const auto key=separator==std::string::npos?std::string{}:line.substr(0,separator);
            if(section=="[Document]"&&key=="format_version") {
                require(!version&&line.substr(separator+1)=="58","Source must use native Part envelope 58");version=true;
                pending<<"format_version=59\nflexibility=[]\n";continue;
            }
            require(section!="[Document]"||key!="flexibility","Unexpected flexibility in old source");
            if(section=="[Document]"&&key=="family") {
                require(!family,"Duplicate native Family storage");family=true;
                auto value=Json::parse(line.substr(separator+1));convert_family(value);line=key+'='+value.dump();
            } else if(section.starts_with("[Container.")&&key=="param.cpp_history") {
                auto row=Json::parse(line.substr(separator+1));nested_history(row);line=key+'='+row.dump();
            }
            pending<<line<<'\n';
        }
        require(version&&family,"Missing native Part format or Family storage");return {pending.str(),cache.str()};
    }
};
}
int main(int argc,char** argv) {try {
    require(argc==4||argc==5,"Usage: zima_convert_part_58 SOURCE NEW_COPY REPORT [--retain-calculation]");
    const bool retain=argc==5;require(!retain||std::string_view(argv[4])=="--retain-calculation","Unknown conversion option");
    const auto source=std::filesystem::absolute(std::filesystem::u8path(argv[1])).lexically_normal();
    const auto output=std::filesystem::absolute(std::filesystem::u8path(argv[2])).lexically_normal();
    const auto report=std::filesystem::absolute(std::filesystem::u8path(argv[3])).lexically_normal();
    auto temporary=output;temporary+=".pending-conversion";
    require(source!=output&&!std::filesystem::exists(output)&&!std::filesystem::exists(temporary),"Conversion requires a new independent destination");
    require(report!=source&&report!=output&&!std::filesystem::exists(report),"Report must be a new independent file");
    std::filesystem::create_directories(output.parent_path());
    struct RemoveTemporary {std::filesystem::path path;~RemoveTemporary(){std::error_code error;std::filesystem::remove(document::native_file_io_path(path),error);}} cleanup{temporary};
    const auto original=read(source);Converter converter;converter.recalculate=!retain;
    auto [pending,cache]=converter.prepare(original);write(temporary,pending);
    auto part=document::PartDocument::load(temporary);const auto authored=part.serialized();
    // The current writer materializes required defaults of authored features
    // (including STEP validity metadata) before the new root fingerprint is
    // attached. Reusing the old raw INI row would hash a different definition.
    part.save(temporary);pending=read(temporary);
    if(!cache.empty()) {
        std::istringstream lines(cache);std::ostringstream updated;std::string line;bool found=false;
        while(std::getline(lines,line)) {
            if(line.starts_with("definition_fingerprint=")){require(!found,"Duplicate cache fingerprint");found=true;line="definition_fingerprint="+authored.at("calculation_definition_fingerprint").get<std::string>();}
            updated<<line<<'\n';
        }
        require(found,"Missing original cache fingerprint");write(temporary,pending+updated.str());
    }
    std::vector<kernel::BodyResult> previous;part=document::PartDocument::load(temporary,&previous);
    require(part.serialized()==authored,"Restoring calculated data changed the authored document");
    const auto calculated=converter.calculate(part,previous);part.save(output,calculated);
    std::vector<kernel::BodyResult> restored;const auto reopened=document::PartDocument::load(output,&restored);
    require(reopened.serialized()==authored&&restored.size()==calculated.size(),"Native readback changed authored data or history count");
    for(std::size_t i=0;i<calculated.size();++i)require(document::same_cache_value(document::serialize_body_result(restored[i]),document::serialize_body_result(calculated[i])),"Native readback changed geometry or reference data");
    require(read(source)==original,"Source changed during conversion");
    std::filesystem::create_directories(report.parent_path());
    write(report,Json{{"source_unchanged",true},{"native_readback_exact",true},{"authored_definition_unchanged",true},{"regenerated",!retain},{"nested_parts",converter.nested_parts},{"checks",converter.evidence}}.dump(2)+'\n');
    std::cout<<"Part 58/81 -> 59/82: independent copy, exact readback, "<<(retain?"retained calculation":"regenerated")<<", nested Parts "<<converter.nested_parts<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
