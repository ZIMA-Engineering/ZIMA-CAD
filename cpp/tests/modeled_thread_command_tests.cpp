#include "profile_command_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <fstream>
#include <iostream>
#include <numbers>
using namespace zima;
using commands::Json;
namespace fs=std::filesystem;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b){check(std::abs(a-b)<std::max(1.,std::abs(b))*1e-7,"Thread volumes differ");}
void verify(fs::path directory) {
    kernel::OcctKernel engine;workspace::Workspace live;
    command_host::Options options;
    options.settings=[] {command_host::Settings result;result.templates={fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return result;};
    command_host::Host host(live,engine,directory,options);
    const auto run=[&](const char* command,Json args=Json::object()) {
        auto result=host.execute({{"command",command},{"arguments",std::move(args)}});
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        return result;
    };
    const auto volume=[&] {
        auto body=live.open_part(live.active_document_id())->session.calculated_boundaries().back();
        check(body.calculation_errors.empty(),"Thread result is unresolved");
        engine.ensure_body_properties(body);return body.volume;
    };
    for(const std::string kind:{"shaft","opening","hole"}) {
        const auto name="modeled-"+kind;
        run("new",{{"type","part"},{"name",name}});
        auto* state=live.open_part(live.active_document_id());
        const auto make=[&](const char* command,Json args){return run(command,std::move(args));};
        std::string stock;
        if(kind=="shaft")stock=test::circular_commands(make,{{"radius_mm",5},{"height_mm",9}}).data.at("container");
        else stock=test::rectangular_commands(make,{{"length_mm",20},{"width_mm",20},{"height_mm",20}}).data.at("container");
        const auto prefix=kind=="shaft"?"shaft_thread":kind;
        Json arguments;
        if(kind=="shaft") {
            const auto& doc=state->session.document();
            arguments={{"cylinder",{{"owner",stock},{"key",test::profile_key(doc,stock,"side")}}},
                {"start",{{"owner",stock},{"key",test::profile_key(doc,stock,"z_min")}}},
                {"designation","M10"},{"length_mm",4},{"runout_enabled",false}};
        } else if(kind=="opening")arguments={{"type","metric"},{"designation","M10"},{"bore_length_mm",9},
            {"thread_length_mm",4},{"runout_pitch_factor",0},{"chamfer_enabled",false},
            {"drill_point_enabled",false},{"placement",{{"z",-10}}}};
        else arguments={{"type","metric"},{"diameter_mm",8.376},{"bore_length_mm",9},
            {"thread_length_mm",4},{"thread_pitch_mm",1.5},{"thread_diameter_mm",10},
            {"entrance_chamfer_mm",0},{"drill_point_enabled",false},{"placement",{{"z",-10}}}};
        const auto id=run((prefix+".create").c_str(),arguments).data.at("container").get<std::string>();
        const auto plain_volume=volume();
        const auto set=[&](Json values){values["container"]=id;return run((prefix+".set").c_str(),std::move(values)).data;};
        for(const bool left:{false,true}) {
            set({{"modeled",true},{"left_handed",left}});
            const auto modeled_volume=volume();
            check(modeled_volume<plain_volume-1e-4,"Modeled thread did not remove material");
            const auto native=state->session.document().serialized();
            const auto fingerprint=state->session.calculated_boundaries().back().source_fingerprint;
            const auto calls=kernel::body_calculation_count.load(),revision=state->session.revision();
            check(!set({{"modeled",true},{"left_handed",left}}).at("changed").get<bool>(),"Unchanged thread was committed");
            check(kernel::body_calculation_count==calls&&state->session.revision()==revision,"Unchanged thread recalculated or created Undo");
            set({{"modeled",false}});near(volume(),plain_volume);
            run("undo");check(state->session.document().serialized()==native,"Thread Undo lost its definition");
            check(state->session.calculated_boundaries().back().source_fingerprint==fingerprint,"Thread Undo lost calculated identity");
            run("redo");near(volume(),plain_volume);
            set({{"modeled",true}});near(volume(),modeled_volume);
            run("save");std::vector<kernel::BodyResult> loaded;
            auto reopened=document::PartDocument::load(directory/(name+".prtz"),&loaded);
            check(*reopened.find_container(id)==*state->session.document().find_container(id),"Modeled thread native round trip changed its definition");
            check(!loaded.empty()&&loaded.back().source_fingerprint==state->session.calculated_boundaries().back().source_fingerprint,"Modeled thread native cache changed identity");
            const auto regenerated=engine.evaluate_history(reopened.kernel_operations());
            auto result=regenerated.back();engine.ensure_body_properties(result);near(result.volume,modeled_volume);
            std::cout<<kind<<" left="<<left<<" round trip/Undo/Redo passed"<<std::endl;
        }
    }
    // Both published v9 and the immediately preceding Part representation
    // convert explicitly to cosmetic defaults. Opening alone is read-only.
    for(const auto& path:{fs::path("cpp/tests/fixtures/native-v9/HHB-ISO4014-M12x060.prtz"),
            fs::path("config/templates/START_PART_mm.prtz")}) {
        std::ifstream input(path,std::ios::binary);const std::string before((std::istreambuf_iterator<char>(input)),{});
        std::vector<kernel::BodyResult> cache;const auto calls=kernel::body_calculation_count.load();
        auto doc=document::PartDocument::load(path,&cache);
        check(doc.serialized().at("format_version")==100,"Old Part was not converted");
        for(const auto& feature:doc.history)check(!feature.thread.modeled&&!feature.hole.thread_modeled&&!feature.shaft_thread.modeled,"Old thread changed to modeled geometry");
        check(kernel::body_calculation_count==calls,"Old file opening recalculated material");
        std::ifstream again(path,std::ios::binary);check(std::string((std::istreambuf_iterator<char>(again)),{})==before,"Opening changed source file");
        const auto dest=directory/path.filename();doc.save(dest,cache);
        check(document::PartDocument::load(dest).serialized()==doc.serialized(),"Converted Part lost authored definitions");
    }
}
}
int main(){try{
    const auto root=fs::canonical(fs::temp_directory_path());
    const auto directory=root/("zima-modeled-thread-"+kernel::make_stable_id());
    check(fs::create_directory(directory),"Cannot create thread test directory");verify(directory);
    check(directory.parent_path()==root,"Unexpected cleanup path");fs::remove_all(directory);
    std::cout<<"Modeled thread command contracts passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
