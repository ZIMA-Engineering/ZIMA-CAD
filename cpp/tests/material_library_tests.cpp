#include <zima/document/material_library.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/physical_properties.hpp>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
namespace fs=std::filesystem;using namespace zima;
namespace {
void require(bool yes,const char* text){if(!yes)throw std::runtime_error(text);}
void write(const fs::path& path,const std::string& data){std::ofstream out(path,std::ios::binary);out.write(data.data(),static_cast<std::streamsize>(data.size()));if(!out)throw std::runtime_error("Cannot create fixture");}
void verify(const fs::path& directory) {
    std::size_t count=0;
    for(const auto& entry:fs::recursive_directory_iterator("config/materials"))if(entry.is_regular_file() && entry.path().extension()==".matz") {
        const auto data=document::load_material_library(entry.path());
        require(!data.properties.at("MATERIAL_NAME").empty() && data.properties.contains("MASS_DENSITY"),"Bundled material lost its name or density");
        require(data.descriptions.at("MASS_DENSITY").at("cs")=="Hustota","Bundled Czech description was lost");++count;
        const auto roundtrip=directory/"roundtrip.matz";
        write(roundtrip,document::serialize_material_library(data));
        require(document::load_material_library(roundtrip)==data,"Material serialization changed properties, units or descriptions");
        for(const auto& extension:{".csv",".json"}){
            auto path=directory/(std::string("exchange")+extension);
            write(path,document::serialize_material_exchange(data,path.extension()==".csv"));
            require(document::load_material_exchange(path)==data,"Exchange changed material properties, units or descriptions");
        }
    }
    require(count==75,"Bundled material coverage incomplete");
    for(const auto& [name,density]:std::map<std::string,double>{{"PLA",1.17},{"PETG",1.25},{"ABS",1.04},
            {"ASA",1.13},{"PC",1.19},{"CoPA",1.12},{"TPU-95A",1.22}}) {
        const auto data=document::load_material_library(fs::path("config/materials/09_filament")/(name+"-FFF.matz"));
        require(data.properties.at("MATERIAL_NAME")==name+" (FFF)"&&!data.properties.at("REFERENCE_GRADE").empty()&&
                data.properties.at("SOURCE_URL").starts_with("https://"),"Filament reference grade or source missing");
        for(const auto& [key,value]:data.properties)for(const auto* lang:{"cs","en","de","fr","ru","it","pl"})
            require(!data.descriptions.at(key).at(lang).empty(),"Filament property translation missing");
        require(!data.properties.contains("YOUNG_MODULUS")&&!data.properties.contains("STRESS_LIMIT_FOR_TENSION")&&
                data.units.at("PRINT_YOUNG_MODULUS_XY")=="MPa","Invalid printed specimen properties");
        if(name=="TPU-95A"){
            require(data.properties.at("HARDNESS")=="95 Shore A"&&!data.properties.contains("PRINT_YOUNG_MODULUS_Z")&&
                    std::abs(std::stod(data.properties.at("MASS_DENSITY_MIN"))+
                             std::stod(data.properties.at("MASS_DENSITY_MAX"))-2*density)<1e-10,"Incorrect TPU range");
        }else{
            require(data.units.at("PRINT_YOUNG_MODULUS_Z")=="MPa"&&data.units.at("PRINT_TENSILE_STRENGTH_Z")=="MPa"&&
                    data.units.at("PRINT_TENSILE_STRENGTH_XY")=="MPa"&&data.units.at("GLASS_TRANSITION_TEMPERATURE")=="C",
                    "Directional or thermal specimen data missing");
        }
        auto part=document::PartDocument::create_default();
        part.physical_parameters=data.properties;part.physical_parameter_units=data.units;
        part.material_parameter_descriptions=data.descriptions;
        const auto file=directory/"filament.prtz";
        part.save(file);
        const auto stored=document::PartDocument::load(file);
        const auto converted=document::material_density_kg_mm3(stored);
        require(converted&&std::abs(*converted*1e6-density)<1e-10&&stored.physical_parameters==data.properties&&
                stored.physical_parameter_units==data.units&&stored.material_parameter_descriptions==data.descriptions,
                "Filament data or density changed in a native Part");
    }
    const auto csv=directory/"sample.csv",json=directory/"sample.json";
    write(csv,"property;value;unit;description.cs\r\nMATERIAL_NAME;\"A;\"\"B\"\"\";;Jméno\r\nYIELD_STRENGTH;235;MPa;Mez kluzu");
    require(document::load_material_exchange(csv).properties.at("MATERIAL_NAME")=="A;\"B\"","Quoted text was not restored");
    auto reject=[&](const auto& file,const auto& text){
        write(file,text);
        try{static_cast<void>(document::load_material_exchange(file));}
        catch(const std::exception&){return;}
        throw std::runtime_error("Malformed exchange material accepted");
    };
    reject(csv,"property,value,unit\nMATERIAL_NAME,A,\nMATERIAL_NAME,B,");
    reject(csv,"property,value,unit\nMATERIAL_NAME,\"unfinished,");
    reject(csv,"property,value,unit\nMATERIAL_NAME,A,\nYIELD_STRENGTH,235,mm");
    reject(csv,"property,value,unit\nMATERIAL_NAME,A,\nYIELD_STRENGTH,NaN,MPa");
    reject(json,R"({"properties":[{"key":"MATERIAL_NAME","value":"A","value":"B"}]})");
    reject(json,R"({"properties":[{"key":"MATERIAL_NAME","value":"A"},{"key":"BAD=KEY","value":"B"}]})");
    for(const auto& [relative,density]:std::initializer_list<std::pair<const char*,double>>{
        {"07_wood/solid_timber/Spruce-MC12.matz",440},
        {"07_wood/solid_timber/Pine-MC12.matz",470},
        {"07_wood/solid_timber/Oak-MC12-15.matz",710},
        {"07_wood/solid_timber/Beech-MC12.matz",710},
        {"07_wood/wood_based_panels/OSB3-EN300-rho600.matz",600},
        {"04_plastics/polystyrenes/EPS-rho015.matz",15},
        {"04_plastics/polystyrenes/EPS-rho020.matz",20},
        {"04_plastics/polystyrenes/EPS-rho025.matz",25},
        {"04_plastics/polystyrenes/EPS-rho030.matz",30},
        {"04_plastics/polystyrenes/XPS-rho030.matz",30},
        {"04_plastics/polystyrenes/XPS-rho037.matz",37}}) {
        const auto data=document::load_material_library(fs::path("config/materials")/relative);
        require(data.units.at("MASS_DENSITY")=="kg/m^3"&&std::stod(data.properties.at("MASS_DENSITY"))==density,
            "Wood/polystyrene reference density or units changed");
        require(!data.properties.contains("YOUNG_MODULUS")&&!data.properties.contains("STRESS_LIMIT_FOR_COMPRESSION"),
            "A mass-only material acquired unsupported mechanical properties");
        auto part=document::PartDocument::create_default();
        part.physical_parameters=data.properties;part.physical_parameter_units=data.units;
        const auto converted=document::material_density_kg_mm3(part);
        require(converted&&std::abs(*converted*1e9-density)<1e-10,
            "Material density did not convert to native mass units");
        for(const auto& [key,value]:data.properties)for(const auto* language:{"cs","en","de","fr","ru"})
            require(!data.descriptions.at(key).at(language).empty(),"New material description is not localized");
    }
    const auto unicode=directory/fs::path(u8"Český materiál.MATZ");
    const std::string material="[Material]\r\nName = Český materiál\r\n[Properties]\r\nMASS_DENSITY = 2700\r\nCONDITION = A=B;C # literal\r\n[PropertyUnits]\r\nMASS_DENSITY = kg/m^3\r\n[ParameterDescriptions]\r\nMASS_DENSITY\\cs = Hustota\r\nMASS_DENSITY\\en = Mass density\r\n";
    write(unicode,std::string("\xef\xbb\xbf")+material);
    const auto data=document::load_material_library(unicode);
    require(data.properties.at("MATERIAL_NAME")=="Český materiál" && data.properties.at("CONDITION")=="A=B;C # literal" && data.descriptions.at("MASS_DENSITY").at("en")=="Mass density","Unicode, literal text or language maps were changed");
    write(unicode,document::serialize_material_library(data));
    require(document::load_material_library(unicode)==data,"Material serialization lost Unicode or literal text");
    auto edited=data;edited.properties["MASS_DENSITY"]="2800";edited.properties["MATERIAL_NAME"]="Edited material";
    write(unicode,document::serialize_material_library(edited));
    require(document::load_material_library(unicode)==edited,"Material property edit did not round-trip");
    edited.properties["MASS_DENSITY"]="-1";bool invalid_edit=false;
    try{static_cast<void>(document::serialize_material_library(edited));}catch(const std::exception&){invalid_edit=true;}
    require(invalid_edit&&document::load_material_library(unicode).properties.at("MASS_DENSITY")=="2800","Invalid edit changed the saved material");
    const auto rejected=[&](const std::string& input) {
        write(unicode,input);bool failed=false;try{static_cast<void>(document::load_material_library(unicode));}catch(const std::exception&){failed=true;}require(failed,"Invalid material library accepted");
    };
    rejected("");rejected("[Material]\nName=Missing properties");rejected(material+"[Properties]\nX=1\n");
    rejected(material+"MASS_DENSITY\\cs=Duplicate\n");rejected(material+"[Unknown]\nValue=1\n");
    rejected(material+"broken line\n");rejected(material+std::string(1,'\0'));rejected(material+"BAD="+std::string(1,static_cast<char>(0xff)));
    auto invalid=material;invalid.replace(invalid.find("2700"),4,"-1");rejected(invalid);
    invalid=material;invalid.replace(invalid.find("kg/m^3"),6,"MPa");rejected(invalid);
    rejected("[Material]\nName=Al\n[Properties]\nMATERIAL_NAME=Duplicate\n");
    rejected(std::string(16*1024*1024+1,'x'));
    bool missing=false;try{static_cast<void>(document::load_material_library(directory/"missing.matz"));}catch(const std::exception&){missing=true;}require(missing,"Missing library accepted");
    const auto wrong=directory/"wrong.txt";write(wrong,material);bool extension=false;try{static_cast<void>(document::load_material_library(wrong));}catch(const std::exception&){extension=true;}require(extension,"Wrong extension accepted");
    std::cout<<count<<" bundled materials, Unicode/CRLF/BOM, descriptions, literal text and invalid libraries passed\n";
}
}
int main(){try{const auto parent=fs::canonical(fs::temp_directory_path());const auto directory=parent/("zima-material-library-"+document::PartDocument::create_default().document_id);fs::create_directory(directory);verify(directory);require(directory.parent_path()==parent,"Unsafe cleanup");fs::remove_all(directory);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
