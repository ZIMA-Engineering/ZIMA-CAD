#include <zima/document/material_library.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <charconv>
#include <cmath>
#include <sstream>
#include <stdexcept>
namespace zima::document {
namespace {
std::string trim(std::string text) {
    const auto first=text.find_first_not_of(" \t\r");if(first==std::string::npos)return {};
    return text.substr(first,text.find_last_not_of(" \t\r")-first+1);
}
}
MaterialData load_material_library(const std::filesystem::path& path) {
    auto extension=path.extension().string();std::ranges::transform(extension,extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(extension!=".matz")throw std::invalid_argument("A native material library requires the .matz extension.");
    if(!std::filesystem::is_regular_file(path))throw std::invalid_argument("The material library must be an existing regular file.");
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input)throw std::runtime_error("Cannot open the material library.");
    const auto size=input.tellg();
    if(size<=0 || size>16*1024*1024)throw std::invalid_argument("The material library must contain 1 byte to 16 MiB.");
    std::string content(static_cast<std::size_t>(size),'\0');input.seekg(0);input.read(content.data(),static_cast<std::streamsize>(content.size()));
    if(input.gcount()!=static_cast<std::streamsize>(content.size()) || input.peek()!=std::char_traits<char>::eof())throw std::runtime_error("The material library changed or could not be read completely.");
    if(content.starts_with("\xef\xbb\xbf"))content.erase(0,3);
    if(content.find('\0')!=std::string::npos)throw std::invalid_argument("The material library must be valid UTF-8 text without null characters.");
    try { static_cast<void>(nlohmann::json(content).dump()); }
    catch(const nlohmann::json::exception&){throw std::invalid_argument("The material library must be valid UTF-8 text without null characters.");}
    std::map<std::string,std::map<std::string,std::string>> sections;
    std::istringstream lines(content);std::string line,section;
    while(std::getline(lines,line)) {
        line=trim(std::move(line));if(line.empty() || line.front()=='#' || line.front()==';')continue;
        if(line.front()=='[' && line.back()==']') {
            section=trim(line.substr(1,line.size()-2));
            if(section!="Material" && section!="Properties" && section!="PropertyUnits" && section!="ParameterDescriptions")throw std::invalid_argument("Unknown section in the native material library.");
            if(!sections.try_emplace(section).second)throw std::invalid_argument("Duplicate section or key in the native material library.");
            continue;
        }
        const auto separator=line.find('=');
        if(section.empty() || separator==std::string::npos)throw std::invalid_argument("Invalid native material library line.");
        const auto key=trim(line.substr(0,separator));
        if(key.empty())throw std::invalid_argument("Invalid native material library line.");
        if(!sections.at(section).emplace(key,trim(line.substr(separator+1))).second)throw std::invalid_argument("Duplicate section or key in the native material library.");
    }
    if(!sections.contains("Material") || !sections.contains("Properties") || sections.at("Material").size()!=1 || !sections.at("Material").contains("Name") || sections.at("Material").at("Name").empty())throw std::invalid_argument("The material library requires a name and a Properties section.");
    MaterialData result;result.properties=std::move(sections.at("Properties"));
    if(!result.properties.emplace("MATERIAL_NAME",sections.at("Material").at("Name")).second)throw std::invalid_argument("The material name must be declared only in the Material section.");
    if(sections.contains("PropertyUnits"))result.units=std::move(sections.at("PropertyUnits"));
    if(sections.contains("ParameterDescriptions"))for(const auto& [key,value]:sections.at("ParameterDescriptions")) {
        const auto separator=key.rfind('\\');
        const auto property=separator==std::string::npos?key:key.substr(0,separator),language=separator==std::string::npos?std::string{}:key.substr(separator+1);
        if(!result.descriptions[property].emplace(language,value).second)throw std::invalid_argument("Duplicate section or key in the native material library.");
    }
    validate_material(result);return result;
}
std::string serialize_material_library(const MaterialData& data) {
    validate_material(data);
    const auto name=data.properties.find("MATERIAL_NAME");
    if(name==data.properties.end()||name->second.empty())
        throw std::invalid_argument("The material library requires a name and a Properties section.");
    const auto line=[](const std::string& key,const std::string& value) {
        if(value.find_first_of("\r\n")!=std::string::npos||trim(value)!=value)
            throw std::invalid_argument("Invalid native material library line.");
        return key+" = "+value+"\n";
    };
    std::string result="[Material]\n"+line("Name",name->second)+"\n[Properties]\n";
    for(const auto& [key,value]:data.properties)if(key!="MATERIAL_NAME")result+=line(key,value);
    result+="\n[PropertyUnits]\n";
    for(const auto& [key,value]:data.units)result+=line(key,value);
    result+="\n[ParameterDescriptions]\n";
    for(const auto& [key,languages]:data.descriptions)
        for(const auto& [language,value]:languages)
            result+=line(key+(language.empty()?std::string{}:"\\"+language),value);
    if(result.size()>16*1024*1024)throw std::invalid_argument("The material library must contain 1 byte to 16 MiB.");
    try {static_cast<void>(nlohmann::json(result).dump());}
    catch(const nlohmann::json::exception&){throw std::invalid_argument("The material library must be valid UTF-8 text without null characters.");}
    return result;
}

// The exchange boundary accepts one material. Keep the native MATZ grammar
// separate so that opening a project never changes its serialization contract.
namespace {
using Json=nlohmann::json;
using Row=std::vector<std::string>;
[[noreturn]] void malformed(){throw std::invalid_argument("Invalid material exchange data.");}
void validate_exchange(const MaterialData& data){
    static_cast<void>(serialize_material_library(data));
    auto safe=[](const std::string& key){
        if(key.empty()||trim(key)!=key||key.find_first_of("\r\n=\\")!=std::string::npos||
           key.front()=='#'||key.front()==';'||key.front()=='[')malformed();
    };
    for(const auto& [key,v]:data.properties){
        safe(key);
        if(key=="YIELD_STRENGTH"||key=="PROOF_STRENGTH_0_2"||key=="TENSILE_STRENGTH"||
           key=="FATIGUE_LIMIT"||key=="ELONGATION_PERCENT"){
            const auto unit=data.units.contains(key)?data.units.at(key):std::string{};
            const auto choices=material_unit_choices(key);
            if(std::ranges::find(choices,unit)==choices.end())malformed();
            if(!v.empty()){
                double n{};
                auto parsed=std::from_chars(v.data(),v.data()+v.size(),n);
                if(parsed.ec!=std::errc{}||parsed.ptr!=v.data()+v.size()||!std::isfinite(n)||n<0)malformed();
            }
        }
    }
    for(const auto& [key,translations]:data.descriptions)
        for(const auto& [lang,v]:translations)if(!lang.empty())safe(lang);
}
std::string field(const std::string& value){
    std::string result="\"";
    for(auto c:value){
        if(c=='"')result+='"';
        result+=c;
    }
    return result+'"';
}
std::vector<Row> read_csv(std::string_view input){
    const auto header=input.substr(0,input.find_first_of("\r\n"));
    const char delim=header.find(';')==std::string_view::npos?',':';';
    std::vector<Row> rows;
    Row row;
    std::string cell;
    bool quoted=false,closed=false;
    for(std::size_t n=0;n<input.size();++n){
        auto c=input[n];
        if(quoted){
            if(c!='"')cell+=c;
            else if(n+1<input.size()&&input[n+1]=='"'){cell+=c;++n;}
            else{quoted=false;closed=true;}
        }else if(c==delim||c=='\n'||c=='\r'){
            if(row.size()>132||rows.size()>4097)malformed();
            row.push_back(std::move(cell));cell.clear();closed=false;
            if(c!=delim){
                if(c=='\r'&&n+1<input.size()&&input[n+1]=='\n')++n;
                if(row.size()!=1||!row.front().empty())rows.push_back(std::move(row));
                row.clear();
            }
        }else if(closed)malformed();
        else if(c=='"'){if(!cell.empty())malformed();quoted=true;}
        else cell+=c;
    }
    if(quoted)malformed();
    if(!row.empty()||closed||!cell.empty()){row.push_back(cell);rows.push_back(std::move(row));}
    return rows;
}
}
std::string serialize_material_exchange(const MaterialData& data,bool csv){
    validate_exchange(data);
    if(!csv){
        Json items=Json::array();
        for(auto& [key,v]:data.properties){
            Json row={{"key",key},{"value",v}};
            if(data.units.contains(key))row["unit"]=data.units.at(key);
            if(data.descriptions.contains(key))row["descriptions"]=data.descriptions.at(key);
            items.push_back(std::move(row));
        }
        return Json{{"properties",items}}.dump(2)+"\n";
    }
    std::set<std::string> langs;
    for(auto& [key,names]:data.descriptions)for(auto& [lang,text]:names)langs.insert(lang);
    std::string out="\xef\xbb\xbfproperty,value,unit";
    for(auto& lang:langs)out+=","+field("description."+lang);
    out+="\r\n";
    for(auto& [key,value]:data.properties){
        out+=field(key)+","+field(value)+","+field(data.units.contains(key)?data.units.at(key):"");
        for(auto& lang:langs){
            out+=",";
            if(data.descriptions.contains(key)&&data.descriptions.at(key).contains(lang))
                out+=field(data.descriptions.at(key).at(lang));
        }
        out+="\r\n";
    }
    return out;
}
MaterialData load_material_exchange(const std::filesystem::path& path){
    std::string ext=path.extension().string();
    std::ranges::transform(ext,ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(ext!=".json"&&ext!=".csv")malformed();
    if(!std::filesystem::is_regular_file(path))malformed();
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    auto n=in.tellg();
    if(n<=0||n>16*1024*1024)malformed();
    std::string text(static_cast<std::size_t>(n),'\0');
    in.seekg(0);
    if(!in.read(text.data(),std::streamsize(text.size()))||in.peek()!=std::char_traits<char>::eof())malformed();
    if(text.starts_with("\xef\xbb\xbf"))text.erase(0,3);
    MaterialData data;
    if(ext==".json"){
        std::vector<std::set<std::string>> fields;
        auto j=Json::parse(text,[&](int depth,Json::parse_event_t event,Json& node){
            if(depth>8)malformed();
            if(event==Json::parse_event_t::object_start)fields.emplace_back();
            if(event==Json::parse_event_t::object_end)fields.pop_back();
            if(event==Json::parse_event_t::key&&!fields.back().insert(node.get<std::string>()).second)malformed();
            return true;
        });
        if(!j.is_object()||j.size()!=1||!j.at("properties").is_array())malformed();
        for(auto& row:j.at("properties")){
            for(auto& [field,value]:row.items())
                if(field!="key"&&field!="value"&&field!="unit"&&field!="descriptions")malformed();
            auto key=row.at("key").get<std::string>();
            if(!data.properties.emplace(key,row.at("value").get<std::string>()).second)malformed();
            if(row.contains("unit"))data.units[key]=row.at("unit").get<std::string>();
            if(row.contains("descriptions"))row.at("descriptions").get_to(data.descriptions[key]);
        }
    }else{
        const auto rows=read_csv(text);
        if(rows.size()<2)malformed();
        const auto& header=rows.front();
        if(header.size()<3||header[0]!="property"||header[1]!="value"||header[2]!="unit")malformed();
        for(std::size_t j=3;j<header.size();++j)if(!header[j].starts_with("description."))malformed();
        if(std::set<std::string>(header.begin(),header.end()).size()!=header.size())malformed();
        for(std::size_t i=1;i<rows.size();++i){
            const auto& row=rows[i];
            if(row.size()!=header.size()||!data.properties.emplace(row[0],row[1]).second)malformed();
            if(!row[2].empty())data.units[row[0]]=row[2];
            for(std::size_t j=3;j<row.size();++j)
                if(!row[j].empty())data.descriptions[row[0]][header[j].substr(12)]=row[j];
        }
    }
    validate_exchange(data);
    return data;
}
}
