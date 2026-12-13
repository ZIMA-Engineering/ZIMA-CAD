#include <zima/command_host/host.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <iostream>
#include <stdexcept>
#include <set>

using namespace zima;
namespace fs = std::filesystem;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void verify(fs::path directory) {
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
    const auto library=fs::absolute("config/lib/03-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/03-DOWELS");
    std::set<std::string> sources;
    for (const auto* name:{
        "01-HARDENED/HDP-ISO8734-D8x32.prtz", "02-SOFT/DP-ISO2338-D8x32.prtz",
        "03-THREADED/ITDP-ISO8733-D8x32.prtz", "04-TAPER/TP-ISO2339-D8x32.prtz",
        "05-INTERNAL/ITTP-ISO8736-D8x32.prtz", "06-EXTERNAL/ETTP-ISO8737-D8x60.prtz",
        "07-SPRING/SSP-ISO8752-D8x32.prtz"}) {
        const auto copy=directory/fs::path(name).filename();
        fs::copy_file(library/name,copy);
        run("open",{{"path",copy.generic_string()}});
        sources.insert(live.active_document_id());
    }
    require(sources.size()==7,"Pin identities must be independent");
    run("new",{{"type","assembly"},{"name","pin-check"}});
    const auto owner=live.active_document_id();
    for (const auto& source:sources)
        for (int i=0;i<2;++i) run("component.insert",{{"source",source}});
    const auto path=directory/"pin-check.asmz";
    run("save",commands::Json::object());
    require(fs::is_regular_file(path),"Test Assembly was not saved");
    const auto rows=workspace::build_bom_rows_for_source(owner,path,&live);
    require(rows.size()==7,"Distinct pin families must not merge");
    std::set<std::string> standards;
    for (const auto& row:rows) {
        require(sources.contains(row.source_document_id) && row.quantity==2,"Pin occurrence grouping failed");
        const auto& values=row.parameter_values;
        const auto& standard=values.at("standard").at("");
        standards.insert(standard);
        require(values.at("stock").at("")==(standard=="ISO 8737"?"Ø8x60":"Ø8x32"),"Unexpected stock");
        require(!values.at("material").at("").empty() && std::stod(values.at("mass").at(""))>0.,"Missing material or mass");
        for (const auto* lang:{"cs","en","de","fr","ru","it","pl"})
            require(!values.at("name").at(lang).empty(),"Localized name missing from BOM");
    }
    require(standards.size()==7,"A pin standard was duplicated");
}
}

int main() try {
    const auto root=fs::canonical(fs::temp_directory_path());
    const auto dir=root/("zima-pins-"+document::PartDocument::create_default().document_id);
    require(fs::create_directory(dir),"Could not isolate pin test");
    verify(dir);
    require(dir.parent_path()==root,"Invalid test directory");
    fs::remove_all(dir);
    std::cout<<"Pin families, occurrences and localized BOM values passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
