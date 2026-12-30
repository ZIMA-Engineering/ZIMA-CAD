#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <fstream>
#include <zima/workspace/component_operations.hpp>
#include <zima/command_host/host.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/sketch_properties.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <cmath>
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

void edit_shaft(const fs::path& directory) {
    const auto file=directory/"shaft.prtz";
    fs::copy_file("cpp/tests/fixtures/retainers/2026122205.prtz",file);
    workspace::Workspace live;
    kernel::OcctKernel kernel;
    std::vector<kernel::BodyResult> bodies;
    auto part=document::PartDocument::load(file,&bodies);
    const auto id=part.document_id;
    const auto guide_id=part.history.front().id;
    const auto diameter=part.sketches.front().dimensions.front().id;
    const auto length_id=part.sketches.front().dimensions.at(1).id;
    require(part.history.front().feature_kind==document::FeatureKind::Sketch,
        "Shaft dimensions must have their own longitudinal Sketch");
    live.add_part(std::move(part),std::move(bodies),file);
    live.display_top_level(id);
    live.activate(id);
    const auto edit=[&](const std::string& target,double d,const std::string& key={}) {
        const auto& doc=live.open_part(target)->session.document();
        auto sketch=doc.sketches.front();
        require(sketch.set_dimension_value(key.empty()?diameter:key,d),"Cannot edit split pin input");
        require(workspace::commit_part_sketch_properties(live,kernel,target,std::move(sketch),
            workspace::sketch_properties_placement(*doc.find_container(guide_id))),"No shaft edit committed");
        static_cast<void>(workspace::regenerate_part(live,kernel,target));
    };
    const auto check=[&](const document::PartDocument& doc,double d,double length) {
        const auto& sketch=doc.sketches.front();
        const auto& gauge=sketch.segments.at(0);
        const auto point=[&](const auto& key) {
            const auto* p=sketch.find_point(key);
            require(p!=nullptr,"Missing point on split pin gauge");
            return sketch.world_point(p->x,p->y);
        };
        const auto a=point(gauge.first_point_id),b=point(gauge.second_point_id);
        const auto center=point(sketch.circles.at(0).center_point_id);
        const auto near=[](double x,double y){return std::abs(x-y)<1.e-7;};
        require(sketch.owner_container_id==guide_id&&sketch.dimensions.front().id==diameter&&
            near(center.x,0)&&near(center.y,0)&&near(center.z,0)&&near(std::abs(sketch.resolved_normal.x),1)&&
            near(sketch.circles.front().radius,d/2),"Shaft section moved or changed diameter");
        require(near(a.x,0)&&near(a.y,0)&&near(a.z,-d/2)&&near(b.x,0)&&near(b.y,0)&&near(b.z,length-d/2),
            "Length must run from the eye neck to the straight short tip");
        const auto& shank=doc.history.at(1).feature;
        if(!shank.symmetric||!near(shank.sides[0].length,d/2))
            throw std::runtime_error("Shaft radius after regeneration in "+doc.name+" at D="+
                std::to_string(d)+" is "+std::to_string(shank.sides[0].length));
    };
    const auto current=[&](const std::string& target,double d) {
        const auto& session=live.open_part(target)->session;
        check(session.document(),d,32);
        require(session.calculated_boundaries().back().calculation_errors.empty(),"Shaft edit failed");
    };
    current(id,20);
    edit(id,40,length_id);
    edit(id,36);
    check(live.open_part(id)->session.document(),36,40);
    edit(id,24);
    edit(id,32,length_id);
    current(id,24);
    edit(id,20);
    edit(id,24);current(id,24);
    edit(id,16);current(id,16);
    const auto straight=workspace::open_family_instance(live,kernel,id,"ISO1234-3.2x32-S");
    current(straight,16);
    edit(straight,22);current(straight,22);current(id,22);
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Undo),"Shaft Undo failed");
    current(id,16);current(straight,16);
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Redo),"Shaft Redo failed");
    current(id,22);current(straight,22);
    const auto longer=workspace::open_family_instance(live,kernel,id,"ISO1234-3.2x40-B");
    check(live.open_part(longer)->session.document(),22,40);
    edit(longer,26);
    current(id,26);current(straight,26);
    check(live.open_part(longer)->session.document(),26,40);
    bool rejected=false;
    try {edit(longer,30);}
    catch(const std::exception& e){rejected=std::string(e.what()).find("required condition")!=std::string::npos;}
    require(rejected,"Shared shaft no longer fits the evaluated 32 mm variant");
    current(id,26);current(straight,26);
    check(live.open_part(longer)->session.document(),26,40);
    const auto& generic=live.open_part(id)->session;
    generic.document().save(file,generic.calculated_boundaries());
    check(document::PartDocument::load(file),26,32);
    check(workspace::read_family_part(nullptr,file,longer,bodies),26,40);
}

void member_shaft(const fs::path& directory) {
    const auto file=directory/"members.prtz";
    fs::copy_file("config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/02-RETAINERS/01-SPLIT/SP-ISO1234-D03.2x032-generated.prtz",file);
    workspace::Workspace live;
    kernel::OcctKernel kernel;
    std::vector<kernel::BodyResult> bodies;
    auto part=document::PartDocument::load(file,&bodies);
    const auto id=part.document_id;
    live.add_part(std::move(part),std::move(bodies),file);
    const auto bent=workspace::open_family_instance(live,kernel,id,"ISO1234-3.2x32-B");
    const auto other=workspace::open_family_instance(live,kernel,id,"ISO1234-3.2x40-S");
    const auto check=[](const auto& doc,double d,double length) {
        const auto& sketch=doc.sketches.front();
        require(sketch.segments.empty()&&sketch.circles.size()==1&&sketch.dimensions.size()==1,
            "Only the shaft diameter belongs in the guide");
        require(std::abs(sketch.circles.front().radius-d/2)<1e-8&&
                std::abs(doc.history.at(1).feature.sides[0].length-d/2)<1e-8&&
                std::abs(doc.history.at(2).feature.sides[0].length-length)<1e-8,"Wrong shaft or leg");
    };
    const auto current=[&](double d) {
        check(live.open_part(bent)->session.document(),d,32);
        check(live.open_part(other)->session.document(),25,40);
        check(live.open_part(id)->session.document(),20,32);
    };
    const auto edit=[&](double d) {
        const auto& doc=live.open_part(bent)->session.document();
        auto sketch=doc.sketches.front();
        require(sketch.set_dimension_value(sketch.dimensions.front().id,d),"Shaft diameter edit failed");
        require(workspace::commit_part_sketch_properties(live,kernel,bent,std::move(sketch),
            workspace::sketch_properties_placement(doc.history.front())),"Shaft diameter unchanged");
        static_cast<void>(workspace::regenerate_part(live,kernel,bent));
    };
    current(20);
    edit(22); current(22);
    edit(18); current(18);
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Undo),"Member Undo failed");
    current(22);
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Redo),"Member Redo failed");
    current(18);
    bool rejected=false;
    try {edit(30);}
    catch(const std::exception& e){rejected=std::string(e.what()).find("required condition")!=std::string::npos;}
    require(rejected,"Invalid shaft diameter accepted");
    current(18);
    const auto& generic=live.open_part(id)->session;
    generic.document().save(file,generic.calculated_boundaries());
    check(workspace::read_family_part(nullptr,file,bent,bodies),18,32);
    check(workspace::read_family_part(nullptr,file,other,bodies),25,40);
}

void states(const fs::path& directory) {
    kernel::OcctKernel kernel;
    const auto library=fs::absolute("config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/02-RETAINERS");
    const auto check=[&](fs::path file,std::string initial,std::string other,std::string stock,std::string replacement={},bool locked=false) {
        const auto copy=directory/file.filename();
        fs::copy_file(library/file,copy);
        const auto path=directory/(file.stem().string()+".asmz");
        const auto bytes=[&]{
            std::ifstream input(copy,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(input),{});
        };
        const auto before=bytes();
        std::string source,first,changed,occurrence;
        for(int pass=0;pass<3;++pass) {
            workspace::Workspace live;
            std::vector<kernel::BodyResult> bodies;
            if(locked)live.part_write_error=[copy](const auto& file)->std::string{return file==copy?"Read only":"";};
            const auto part=document::PartDocument::load(copy,&bodies);
            source=part.document_id;
            live.add_part(part,bodies,copy);
            first=workspace::open_family_instance(live,kernel,source,initial,false);
            changed=workspace::open_family_instance(live,kernel,source,other,false);
            require(first!=changed,"Variant identity lost");
            if(locked) {
                const auto denied=[&](auto attempt){
                    try{attempt();}catch(const std::invalid_argument& error){if(std::string(error.what())=="Read only")return;throw;}
                    throw std::runtime_error("Catalogue change accepted");
                };
                auto& member=live.open_part(first)->session;
                auto next=member.document();next.name="Unwanted";
                denied([&]{member.commit_metadata(next);});
                denied([&]{member.commit(next,member.calculated_boundaries());});
                denied([&]{(void)workspace::prepare_document_save(live,source,copy);});
                denied([&]{(void)live.save_copy(first,directory/"new.prtz");});
                require(member.document().name!="Unwanted"&&!live.open_part(source)->session.is_dirty(),"Catalogue marked dirty");
                workspace::Workspace project;
                project.part_write_error=live.part_write_error;
                project.add_part(part,bodies,directory/"project.prtz");
                denied([&]{(void)workspace::prepare_document_save(project,source,copy);});
                require(!project.part_read_only(source),"Project copy locked");
                auto local=part;local.name="Project";
                project.open_part(source)->session.commit_metadata(local);
                require(project.open_part(source)->session.is_dirty(),"Project edit ignored");
            } else if(!pass) {
                // Inserting a Family member requires saving its evaluated
                // record in the project copy of the generic before reopening.
                const auto& generic=live.open_part(source)->session;
                generic.document().save(copy,generic.calculated_boundaries());
            }
            workspace::Workspace cold;
            cold.part_write_error=live.part_write_error;
            auto assembly=pass?assembly::AssemblyDocument::load(path,workspace::native_source_resolver(cold)):assembly::AssemblyDocument::create_default();
            const auto owner=assembly.document_id;
            live.add_assembly(std::move(assembly),path);
            live.display_top_level(owner);live.activate(owner);
            auto& session=live.open_assembly(owner)->session;
            if(!pass)occurrence=workspace::insert_component(live,owner,first);
            const auto selected=[&] {
                const auto* row=session.document().find_occurrence(occurrence);
                require(row!=nullptr,"Retainer occurrence lost");
                return row->source_document_id;
            };
            require(selected()==(pass==2?changed:first),"Wrong state after reopen");
            if(pass==1) {
                require(workspace::replace_component(live,kernel,owner,occurrence,changed),"Replacement failed");
                require(selected()==changed,"Replacement lost");
                require(workspace::step_document_history(live,owner,workspace::HistoryDirection::Undo)&&selected()==first,"Undo lost state");
                require(workspace::step_document_history(live,owner,workspace::HistoryDirection::Redo)&&selected()==changed,"Redo lost state");
            }
            if(locked){
                const auto saved=workspace::prepare_document_save(live,owner,path).write();
                require(workspace::complete_document_save(live,saved)&&bytes()==before,"Saving assembly changed catalogue");
            }else session.document().save(path);
            for(const auto* opened:{&live,static_cast<workspace::Workspace*>(nullptr)}) {
                const auto rows=workspace::build_bom_rows_for_source(owner,path,opened);
                require(rows.size()==1&&rows[0].quantity==1&&rows[0].source_document_id==selected()&&
                    rows[0].parameters.at("stock")==(!pass||replacement.empty()?stock:replacement)&&std::stod(rows[0].parameters.at("mass"))>0,
                    "Retainer BOM changed");
            }
        }
    };
    check("01-SPLIT/SP-ISO1234-D03.2x032-generated.prtz","ISO1234-3.2x32-B","ISO1234-3.2x32-S","3.2x32");
    check("11-LINCHPIN/LP-DIN11023-D08x42-generated.prtz","8x42-C","8x42-O","8x42");
    const fs::path rolling="../../09-BEARINGS/02-ROLLING";
    check(rolling/"01-BALL/BB-ISO15-2Z-generated.prtz","6205-2Z","6308-2Z","Ø25x52x15 2Z","Ø40x90x23 2Z",true);
    check(rolling/"04-TAPERED/TRB-ISO355-generated.prtz","30205","30206","Ø25x52x16.25","Ø30x62x17.25");
}

void verify(fs::path directory,bool rings,bool generated) {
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
    struct Example { const char* file; const char* standard; const char* stock; const char* legacy_id{}; };
    const std::vector<Example> pins{
        {"01-HARDENED/HDP-ISO8734-D08.0x032.prtz","ISO 8734","Ø8x32","01a26fec61ab7c31b9eef330ce998ee4"},
        {"02-SOFT/DP-ISO2338-D08.0x032.prtz","ISO 2338","Ø8x32","01a26fec62277eba9589c364fd6c4c48"},
        {"03-THREADED/ITDP-ISO8733-D08.0x032.prtz","ISO 8733","Ø8x32","01a26fec61dc7a7f82fb1871bbebca2c"},
        {"04-TAPER/TP-ISO2339-D08.0x032.prtz","ISO 2339","Ø8x32","01a26fec61bb714b9b8ff33b69b2db25"},
        {"05-INTERNAL/ITTP-ISO8736-D08.0x032.prtz","ISO 8736","Ø8x32","01a26fec61f47209b63d114bb614b069"},
        {"06-EXTERNAL/ETTP-ISO8737-D08.0x060.prtz","ISO 8737","Ø8x60"},
        {"07-SPRING/SSP-ISO8752-D08.0x032.prtz","ISO 8752","Ø8x32","01a26fec61b8702bb60efb47276c45ec"}};
    const std::vector<Example> clips{
        {"04-E-CLIPS/EC-DIN6799-D005x0.7.prtz","DIN 6799","Ø5x0.7"},
        {"04-E-CLIPS/EC-CSN022929-D005x0.8.prtz","ČSN 02 2929","Ø5x0.8"},
        {"05-SHAFTS/ESR-DIN471-D020x1.2.prtz","DIN 471","Ø20x1.2"},
        {"05-SHAFTS/ESR-CSN022930-D020x1.2.prtz","ČSN 02 2930","Ø20x1.2"},
        {"06-BORES/ISR-DIN472-D020x1.prtz","DIN 472","Ø20x1"},
        {"06-BORES/ISR-CSN022931-D020x1.prtz","ČSN 02 2931","Ø20x1"}};
    auto examples=rings?clips:pins;
    if(!rings&&generated) {
        examples.push_back({"../01-CLEVIS/01-HEADED/CP-ISO2341-B-D010x050.prtz","ISO 2341","Ø18x54"});
        examples.push_back({"../01-CLEVIS/02-HEADLESS/CP-ISO2340-A-D010x050.prtz","ISO 2340","Ø10x50"});
        examples.push_back({"../01-CLEVIS/03-CSN/CP-CSN022101-D010x050.prtz","ČSN 02 2101","Ø10x50"});
    }
    std::map<std::string,Example> sources;
    for (const auto& example:examples) {
        auto file=library/example.file;
        const auto member=file.stem().string();
        if(generated) {
            const auto mark=rings?member.rfind("-D"):member.rfind('x');
            file.replace_filename(member.substr(0,mark)+"-generated.prtz");
        }
        const auto copy=directory/file.filename();
        if(!generated&&example.legacy_id) {
            std::vector<kernel::BodyResult> bodies;
            const auto part=workspace::read_family_part(nullptr,file,example.legacy_id,bodies);
            require(part.document_id==example.legacy_id,"Lost original pin identity");
            part.save(copy,bodies);
        } else fs::copy_file(file,copy);
        run("open",{{"path",copy.generic_string()}});
        const auto generic=live.active_document_id();
        const auto id=generated?workspace::open_family_instance(live,kernel,generic,member,false):generic;
        sources.emplace(id,example);
    }
    require(sources.size()==examples.size(),"Part identities must be independent");
    std::string name=rings?"ring-check":"pin-check";
    if(generated)name+="-generated";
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
    edit_shaft(dir);
    member_shaft(dir);
    states(dir);
    for(bool generated:{false,true}) {
        verify(dir,false,generated);
        verify(dir,true,generated);
    }
    require(dir.parent_path()==root,"Invalid test directory");
    fs::remove_all(dir);
    std::cout<<"Pin and retaining ring families, occurrences and localized BOM values passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
