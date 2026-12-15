#include <zima/command_host/host.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <iostream>
#include <stdexcept>
#include <set>
#include <map>
#include <vector>

using namespace zima;
namespace fs = std::filesystem;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void verify(fs::path directory,bool rings) {
    kernel::OcctKernel kernel;
    workspace::Workspace live;
    command_host::Options options;
    options.settings=[] {
        return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};
    };
    command_host::Host host(live,kernel,directory,options);
    const auto run=[&](const char* command,commands::Json args) {
        const auto result=host.execute({{"command",command},{"arguments",std::move(args)}});
        if (!result.ok) throw std::runtime_error(std::string(command)+": "+result.message);
    };
    const auto root=fs::absolute("config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS");
    const auto library=root/(rings?"02-RETAINERS":"03-DOWELS");
    struct Example { const char* file; const char* standard; const char* stock; };
    const std::vector<Example> pins{
        {"01-HARDENED/HDP-ISO8734-D8x32.prtz","ISO 8734","Ø8x32"},
        {"02-SOFT/DP-ISO2338-D8x32.prtz","ISO 2338","Ø8x32"},
        {"03-THREADED/ITDP-ISO8733-D8x32.prtz","ISO 8733","Ø8x32"},
        {"04-TAPER/TP-ISO2339-D8x32.prtz","ISO 2339","Ø8x32"},
        {"05-INTERNAL/ITTP-ISO8736-D8x32.prtz","ISO 8736","Ø8x32"},
        {"06-EXTERNAL/ETTP-ISO8737-D8x60.prtz","ISO 8737","Ø8x60"},
        {"07-SPRING/SSP-ISO8752-D8x32.prtz","ISO 8752","Ø8x32"}};
    const std::vector<Example> clips{
        {"04-E-CLIPS/EC-DIN6799-D005x0.7.prtz","DIN 6799","Ø5x0.7"},
        {"04-E-CLIPS/EC-CSN022929-D005x0.8.prtz","ČSN 02 2929","Ø5x0.8"},
        {"05-SHAFTS/ESR-DIN471-D020x1.2.prtz","DIN 471","Ø20x1.2"},
        {"05-SHAFTS/ESR-CSN022930-D020x1.2.prtz","ČSN 02 2930","Ø20x1.2"},
        {"06-BORES/ISR-DIN472-D020x1.prtz","DIN 472","Ø20x1"},
        {"06-BORES/ISR-CSN022931-D020x1.prtz","ČSN 02 2931","Ø20x1"}};
    const auto& examples=rings?clips:pins;
    std::map<std::string,Example> sources;
    for (const auto& example:examples) {
        const auto copy=directory/fs::path(example.file).filename();
        fs::copy_file(library/example.file,copy);
        run("open",{{"path",copy.generic_string()}});
        sources.emplace(live.active_document_id(),example);
    }
    require(sources.size()==examples.size(),"Part identities must be independent");
    const std::string name=rings?"ring-check":"pin-check";
    run("new",{{"type","assembly"},{"name",name}});
    const auto owner=live.active_document_id();
    for (const auto& source:sources)
        for (int i=0;i<2;++i) run("component.insert",{{"source",source.first}});
    const auto path=directory/(name+".asmz");
    run("save",commands::Json::object());
    require(fs::is_regular_file(path),"Test Assembly was not saved");
    const auto rows=workspace::build_bom_rows_for_source(owner,path,&live);
    require(rows.size()==examples.size(),"Distinct catalogue families must not merge");
    std::set<std::string> standards;
    for (const auto& row:rows) {
        require(sources.contains(row.source_document_id) && row.quantity==2,"Part occurrence grouping failed");
        const auto& values=row.parameter_values;
        const auto& standard=values.at("standard").at("");
        standards.insert(standard);
        const auto& expected=sources.at(row.source_document_id);
        require(standard==expected.standard,"Unexpected standard");
        require(values.at("stock").at("")==expected.stock,"Unexpected stock");
        require(!values.at("material").at("").empty() && std::stod(values.at("mass").at(""))>0.,"Missing material or mass");
        for (const auto* lang:{"cs","en","de","fr","ru","it","pl"})
            require(!values.at("name").at(lang).empty(),"Localized name missing from BOM");
    }
    require(standards.size()==examples.size(),"A catalogue standard was duplicated");
}
}

int main() try {
    const auto root=fs::canonical(fs::temp_directory_path());
    const auto dir=root/("zima-pins-"+document::PartDocument::create_default().document_id);
    require(fs::create_directory(dir),"Could not isolate pin test");
    verify(dir,false);
    verify(dir,true);
    require(dir.parent_path()==root,"Invalid test directory");
    fs::remove_all(dir);
    std::cout<<"Pin and retaining ring families, occurrences and localized BOM values passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
