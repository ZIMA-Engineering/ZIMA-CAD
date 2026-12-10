// Explicit offline, copy-only schema authoring. Not a product load fallback.
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/document/file_path.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <nlohmann/json.hpp>

using Json=nlohmann::json;
namespace {
void require(bool valid,const char* text){if(!valid)throw std::runtime_error(text);}
void convert(Json& root) {
    require(root.at("format")=="zima-cad-cpp"&&root.at("type")=="assembly"&&root.at("format_version")==54,"Expected Assembly schema 54");
    for(auto& row:root.at("family").at("evaluated"))convert(row);
    for(auto& m:root.at("mechanisms")) {
        require(!m.contains("kinematics")&&!m.contains("couplings"),"Unexpected spatial fields in old mechanism");
        m["kinematics"]="planar";m["couplings"]=Json::array();m["flexibility"]=Json::array();
        for(auto& j:m.at("joints")){require(!j.contains("coordinate_reference"),"Unexpected coordinate binding");j["coordinate_reference"]=nullptr;}
    }
    root["format_version"]=56;
}
void undo_schema(Json& root) {
    root["format_version"]=54;
    for(auto& row:root.at("family").at("evaluated"))undo_schema(row);
    for(auto& m:root.at("mechanisms")) {m.erase("kinematics");m.erase("couplings");m.erase("flexibility");for(auto& j:m.at("joints"))j.erase("coordinate_reference");}
}
void resolve_expected_paths(Json& root,const std::filesystem::path& output) {
    for(auto& c:root.at("components")) {
        auto p=std::filesystem::u8path(c.at("source_path").get<std::string>());
        if(p.empty())continue;
        if(p.is_relative())p=output.parent_path()/p;
        c["source_path"]=zima::document::path_to_utf8(p.lexically_normal());
    }
    for(auto& member:root.at("family").at("evaluated"))resolve_expected_paths(member,output);
}
}
int main(int argc,char** argv){try {
    require(argc==3,"Usage: zima_convert_assembly_54 SOURCE NEW_COPY");
    const auto source=std::filesystem::absolute(std::filesystem::u8path(argv[1])).lexically_normal();
    const auto output=std::filesystem::absolute(std::filesystem::u8path(argv[2])).lexically_normal();
    require(source!=output&&!std::filesystem::exists(output),"Output must be a new independent copy");
    std::ifstream input(zima::document::native_file_io_path(source),std::ios::binary);require(bool(input),"Cannot open source Assembly");
    std::ostringstream bytes;bytes<<input.rdbuf();require(!input.bad(),"Cannot read source Assembly");
    const auto original=bytes.str();std::istringstream lines(original);std::ostringstream pending;
    std::string line,section;bool version=false,packet=false;Json expected;
    while(std::getline(lines,line)) {
        if(!line.empty()&&line.back()=='\r')line.pop_back();if(!line.empty()&&line.front()=='[')section=line;
        if(section=="[Document]"&&line.starts_with("format_version=")) {
            require(!version&&line=="format_version=40","Expected Assembly envelope 40");version=true;line="format_version=42";
        }else if(line.starts_with("param.cpp_assembly=")) {
            require(!packet,"Duplicate Assembly root");packet=true;
            auto root=zima::document::unpack_cache_storage(Json::parse(line.substr(19)));const auto before=root;
            convert(root);auto proof=root;undo_schema(proof);require(zima::document::same_cache_value(proof,before),"Conversion changed authored data");
            expected=zima::assembly::AssemblyDocument::from_serialized(root).serialized();
            line="param.cpp_assembly="+zima::document::pack_cache_storage(root).dump();
        }
        pending<<line<<'\n';
    }
    require(version&&packet,"Missing Assembly envelope or packet");std::filesystem::create_directories(output.parent_path());
    std::ofstream native(zima::document::native_file_io_path(output),std::ios::binary);native<<pending.str();native.close();require(bool(native),"Cannot write independent Assembly copy");
    const auto reopened=zima::assembly::AssemblyDocument::load(output,{},false);
    resolve_expected_paths(expected,output);
    require(reopened.serialized()==expected,"Converted Assembly readback changed native data");
    std::cout<<"Assembly 40/54 -> 42/56: source unchanged; definition and native calculation packet retained; source hydration must be verified separately\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
