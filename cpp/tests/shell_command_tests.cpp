#include "profile_command_fixture.hpp"
#include "body_measurement_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/shell_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/save_properties.hpp>
#include <zima/kernel/surface_shell_identity.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <numbers>
#include <set>
using namespace zima;
using commands::Json;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double actual,double expected){if(std::abs(actual-expected)>1e-5)throw std::runtime_error("Expected volume "+std::to_string(expected)+", got "+std::to_string(actual));}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});
    if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result;
}
#include "infill_examples.inc"
void verify(const kernel::OcctKernel& kernel,fs::path directory) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings settings;settings.templates={fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return settings;};
    command_host::Host host(live,kernel,directory,options);
    require(host.execute_text("shell.get missing").code=="unsupported_document"&&host.execute_text("shell.faces").code=="unsupported_document","Shell queries without Part failed incorrectly");
    run(host,"new",{{"type","part"},{"name","shell-command"}});
    auto* state=live.open_part(live.active_document_id());const auto document_id=live.active_document_id();
    const auto body=state->session.document().body_history.active_body_id();
    require(host.execute_text("shell.create").code=="missing_input","Shell accepted an empty input");
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","10"},{"height_mm","10"},{"one_sided",true}}).data.at("container").get<std::string>();
    {
        auto& session=state->session;
        const auto& mesh=session.calculated_boundaries().back().mesh;
        const auto center=[&](auto field){
            const auto [low,high]=std::ranges::minmax_element(mesh.vertices,{},field);
            return (field(*low)+field(*high))*.5;
        };
        auto c=document::PartDocument::create_shell_container();
        c.feature_kind=document::FeatureKind::Infill;c.name="Infill";
        c.placement.x=center([](auto p){return p.x;});
        c.placement.y=center([](auto p){return p.y;});
        c.placement.z=center([](auto p){return p.z;});
        const auto apply=[&](double expected){
            const bool edit=session.document().find_container(c.id)!=nullptr;
            require(workspace::commit_shell(live,kernel,document_id,c,
                edit?workspace::ShellEditMode::Replace:workspace::ShellEditMode::Create),"Infill not committed");
            near(test::measured_volume(kernel,session.calculated_boundaries().back()),expected);
        };
        using P=kernel::InfillPattern;
        c.infill={P::Grid,1.,1.,4.};apply(1000.-6.*6.*8.);
        const auto untouched=session.revision();
        const auto calls=kernel::body_calculation_count.load();
        require(!workspace::commit_shell(live,kernel,document_id,c,workspace::ShellEditMode::Replace)&&
            session.revision()==untouched&&kernel::body_calculation_count.load()==calls,"Infill no-op changed history");
        c.infill.pattern=P::Ribs;apply(1000.-6.*8.*8.);
        c.infill={P::Honeycomb,1.,6.,12.};apply(1000.-144.*std::sqrt(3.));
        c.infill={P::Grid,5.,1.,4.};apply(1000.);
        c.infill.wall=5.01;apply(1000.);
        c.infill.wall=4.99;apply(1000.-.02*.02*.02);
        c.infill.wall=1.;c.placement.absolute_rotation_x=18.;c.placement.absolute_rotation_y=-12.;c.placement.absolute_rotation_z=42.;
        require(workspace::commit_shell(live,kernel,document_id,c,workspace::ShellEditMode::Replace),"Infill rotation failed");
        const auto volume=test::measured_volume(kernel,session.calculated_boundaries().back());
        require(volume>488.&&volume<1000.,"Invalid tilted pockets");
        session.document().save(directory/"infill.prtz",session.calculated_boundaries());
        const auto reopened=document::PartDocument::load(directory/"infill.prtz");
        require(reopened.find_container(c.id)&&*reopened.find_container(c.id)==*session.document().find_container(c.id)&&
            reopened.find_container(c.id)->infill==c.infill&&reopened.find_container(c.id)->placement.absolute_rotation_x==18.,
            "Infill definition changed on reload");
        near(test::measured_volume(kernel,kernel.evaluate_history(reopened.kernel_operations()).back()),volume);
        require(session.undo(),"Infill edit Undo failed");
        near(test::measured_volume(kernel,session.calculated_boundaries().back()),1000.-.02*.02*.02);
        require(session.redo(),"Infill edit Redo failed");
        near(test::measured_volume(kernel,session.calculated_boundaries().back()),volume);
        while(session.document().find_container(c.id))require(session.undo(),"Infill creation Undo failed");
        if(std::getenv("ZIMA_BENCH_INFILL")){
            for(double angle:{0.,17.}){
                for(int trial=0;trial<3;++trial){
                    c.placement.absolute_rotation_x=c.placement.absolute_rotation_y=0.;
                    c.placement.absolute_rotation_z=angle;
                    c.infill={P::Grid,1.,.2,1.};
                    const auto start=std::chrono::steady_clock::now();
                    require(workspace::commit_shell(live,kernel,document_id,c,workspace::ShellEditMode::Create),"Infill benchmark failed");
                    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                    const auto v=test::measured_volume(kernel,session.calculated_boundaries().back());
                    std::cout<<"Grid angle="<<angle<<" commit_ms="<<ms<<" volume="<<v<<std::endl;
                    if(angle==0.)near(v,1000.-6.4*6.4*8.);
                    require(session.undo(),"Benchmark Undo failed");
                }
            }
        }
    }
    const auto face=[&](const char* key,const std::string& owner=std::string{}){const auto id=owner.empty()?box:owner;
        const auto& doc=live.open_part(live.active_document_id())->session.document();const auto* source=doc.find_container(id);
        const auto identity=source&&(source->feature_kind==document::FeatureKind::Extrusion||source->feature_kind==document::FeatureKind::Feature)&&std::string_view(key)!="missing"?test::profile_key(doc,id,key):std::string(key);
        return Json{{"owner",id},{"key",identity}};};
    const auto top=face("z_max"),side=face("x_max"),bottom=face("z_min");
    const auto rev=state->session.revision();const auto* cache=state->session.calculated_boundaries().data();
    const auto list=run(host,"shell.faces").data;require(list.at("total")==6&&list.at("items").size()==6,"Shell did not list six input faces");
    require(run(host,"shell.faces",{{"limit",2},{"offset",2}}).data.at("items").size()==2&&run(host,"shell.faces",{{"offset",6}}).data.at("items").empty(),"Shell face pagination failed");
    require(run(host,"shell.faces",{{"owner","missing"}}).data.at("total")==0&&state->session.revision()==rev&&state->session.calculated_boundaries().data()==cache,"Shell face query recalculated or ignored owner filter");
    for(const auto args:std::vector<Json>{{{"limit",0}},{{"limit",5001}},{{"offset",-1}},{{"container",box}}})
        require(!host.execute({{"command","shell.faces"},{"arguments",args}}).ok,"Invalid Shell face query accepted");
    const auto id=run(host,"shell.create",{{"faces",Json::array({top})}}).data.at("container").get<std::string>();
    const auto original=*state->session.document().find_container(id);near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),424);
    run(host,"undo");require(!state->session.document().find_container(id),"Shell create did not Undo in one step");near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),1000);
    run(host,"redo");require(*state->session.document().find_container(id)==original,"Shell Redo changed identities");
    const auto unchanged=state->session.revision();const auto* saved_cache=state->session.calculated_boundaries().data();
    run(host,"shell.get",{{"container",id}});require(!run(host,"shell.set",{{"container",id},{"thickness_mm",1}}).data.at("changed").get<bool>(),"Shell equal properties committed");
    const auto edit_faces=run(host,"shell.faces",{{"container",id}}).data;
    require(edit_faces.at("total")==6&&std::ranges::any_of(edit_faces.at("items"),[&](const auto& item){return item.at("owner")==box&&item.at("key")==top.at("key");}),"Shell edit listed its final result instead of the removed input face");
    require(state->session.revision()==unchanged&&saved_cache==state->session.calculated_boundaries().data(),"Shell query/no-op recalculated");
    for(const auto& patch:std::vector<Json>{{{"thickness_mm",0}},{{"thickness_mm",-.1}},{{"thickness_mm",1000001}},{{"thickness_mm",20}},
        {{"faces",Json::array({top,top})}},{{"faces",Json::array({face("missing")})}},{{"faces",Json::array({face("z_max",id)})}},
        {{"faces",Json::array({Json{{"owner",box},{"key","z_max"},{"instance_path","other"}}})}},{{"faces",Json::array({Json{{"owner",box},{"key","z_max"},{"surface",Json::object()}}})}}}) {
        auto args=patch;args["container"]=id;require(!host.execute({{"command","shell.set"},{"arguments",args}}).ok,"Invalid Shell edit accepted");
        require(state->session.revision()==unchanged&&saved_cache==state->session.calculated_boundaries().data()&&*state->session.document().find_container(id)==original,"Invalid Shell edit partly committed");
    }
    run(host,"shell.set",{{"container",id},{"thickness_mm",2}});near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),712);
    run(host,"undo");near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),424);run(host,"redo");near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),712);
    run(host,"shell.set",{{"container",id},{"thickness_mm",1},{"faces",Json::array({top,side})}});near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),352);
    run(host,"shell.set",{{"container",id},{"faces",Json::array({top,bottom})}});near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),360);
    run(host,"shell.set",{{"container",id},{"faces",Json::array()}});near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),488);
    // A changed source is used by the existing Shell after explicit calculation.
    zima::test::resize_rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"container",box},{"length_mm","12"}});near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),560);
    auto locked=*state->session.document().find_container(id);locked.value_locks.insert("thickness");
    static_cast<void>(workspace::commit_shell(live,kernel,document_id,locked,workspace::ShellEditMode::Replace));
    require(host.execute({{"command","shell.set"},{"arguments",{{"container",id},{"thickness_mm",2}}}}).code=="value_locked","Shell bypassed its Properties lock");
    run(host,"save");std::vector<kernel::BodyResult> saved;const auto loaded=document::PartDocument::load(directory/"shell-command.prtz",&saved);
    require(*loaded.find_container(id)==locked,"Shell native save lost properties/references");near(test::measured_volume(kernel,saved.back()),560);near(test::measured_volume(kernel,kernel.evaluate_history(loaded.kernel_operations()).back()),560);
    // Select only the owning Body, including when another Body has an identical shape.
    const auto other=run(host,"body.create",{{"name","Other"}}).data.at("body").get<std::string>();
    const auto other_box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","20"},{"width_mm","20"},{"height_mm","20"},{"one_sided",true}}).data.at("container").get<std::string>();
    const auto other_faces=run(host,"shell.faces").data;
    require(other_faces.at("total")==6&&std::ranges::all_of(other_faces.at("items"),[&](const auto& value){return value.at("owner")==other_box;}),"Shell mixed different Body inputs");
    require(host.execute({{"command","shell.set"},{"arguments",{{"container",id},{"faces",Json::array({top})}}}}).code=="inactive_body","Shell edited an inactive Body");
    require(host.execute({{"command","shell.create"},{"arguments",{{"faces",Json::array({top})}}}}).code=="invalid_reference","Shell accepted a different Body's face");
    run(host,"body.activate",{{"body",body}});
    // Insertion before the existing Shell must expose the box, not its final cavity.
    run(host,"body.cursor",{{"body",body},{"index",1}});
    require(run(host,"shell.faces").data.at("total")==6,"Shell insertion ignored the history cursor");
    const auto* input=workspace::calculated_operation_input(state->session);
    require(input&&std::abs(test::measured_volume(kernel,*input)-1200)<1e-6,"Borrowed input is not the real insertion boundary");
    const auto pointer=input;
    require(workspace::calculated_operation_input(state->session)==pointer,"Reading operation input copied the body");
    // Current non-planar source: cylinder with one open end.
    run(host,"new",{{"type","part"},{"name","shell-cylinder"}});
    const auto cylinder=zima::test::circular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"radius_mm","10"},{"height_mm","20"}}).data.at("container").get<std::string>();
    run(host,"shell.create",{{"faces",Json::array({face("z_max",cylinder)})}});
    state=live.open_part(live.active_document_id());near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),461*std::numbers::pi);
    // Closed shell: the kernel must preserve both boundaries of a spherical wall.
    run(host,"new",{{"type","part"},{"name","shell-sphere"}});zima::test::spherical_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},10);run(host,"shell.create");
    state=live.open_part(live.active_document_id());near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),4*std::numbers::pi*271/3);
    const auto sphere_shell=state->session.document().history.back().id;
    const auto sphere_faces=[&](const kernel::BodyResult& result) {
        std::set<std::pair<std::string,std::string>> ids;
        for(const auto& ref:result.mesh.triangle_references)ids.emplace(ref.owner_id,ref.semantic_key);
        require(ids.size()==2,"Spherical wall lost its distinct inner/outer faces");
        require(std::ranges::none_of(result.mesh.edges,[&](const auto& edge){return edge.reference.owner_id==sphere_shell;})&&
            std::ranges::none_of(result.mesh.points,[&](const auto& point){return point.reference.owner_id==sphere_shell;}),"Spherical Shell invented reference entities for parameter seams/poles");
        for(const auto& point:result.mesh.vertices) {
            const auto radius=std::hypot(point.x,point.y,point.z);
            require(std::min(std::abs(radius-9),std::abs(radius-10))<1e-5,"Spherical Shell has a wrong inner/outer radius");
        }
        return ids;
    };
    const auto sphere_ids=sphere_faces(state->session.calculated_boundaries().back());run(host,"save");
    auto sphere_loaded=document::PartDocument::load(directory/"shell-sphere.prtz");const auto sphere_cold=kernel.evaluate_history(sphere_loaded.kernel_operations());
    near(test::measured_volume(kernel,sphere_cold.back()),4*std::numbers::pi*271/3);require(sphere_faces(sphere_cold.back())==sphere_ids,"Spherical Shell changed face identities after native reload");
    // A treatment owns new real faces, which the Shell input query must retain.
    run(host,"new",{{"type","part"},{"name","shell-filleted"}});state=live.open_part(live.active_document_id());
    auto treated=state->session.document();auto block=zima::test::rectangular_feature(treated,{100,80,50});
    auto fillet=document::PartDocument::create_fillet_container({
        {block.id,test::profile_key(treated,block,"edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}},
        {block.id,test::profile_key(treated,block,"edge:x_min:y_min:z_max--x_min:y_min:z_min"),{}}});fillet.edge_treatment.primary_size=5;
    for(const auto& feature:{block,fillet}){treated.insert_history_entry(document::PartHistoryKind::Feature,feature.id);treated.history.push_back(feature);}
    auto treated_results=kernel.evaluate_history(treated.kernel_operations());state->session.commit(std::move(treated),std::move(treated_results));
    const auto treated_faces=run(host,"shell.faces",{{"owner",fillet.id}}).data;
    require(treated_faces.at("total")==2,"Shell did not offer the real Fillet faces of its input body");
    run(host,"shell.create",{{"thickness_mm",2},{"faces",Json::array({face("z_max",block.id)})}});
    near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),(7950+12.5*std::numbers::pi)*50-(7278+4.5*std::numbers::pi)*48);
    // Trimming a sphere introduces a real circular rim. It must survive the
    // seam/pole policy, including its new inward-offset circle at radius 9.
    run(host,"new",{{"type","part"},{"name","shell-hemisphere"}});state=live.open_part(live.active_document_id());
    auto hemisphere=state->session.document();auto ball=zima::test::spherical_feature(hemisphere,10);
    hemisphere.sketches.back().plane=sketcher::SketchPlane::XZ;
    hemisphere.sketches.back().plane_auto=false;
    hemisphere.sketches.back().refresh_default_frame();
    auto cutter=zima::test::rectangular_feature(hemisphere,{40,40,20});cutter.placement.z=10;cutter.combine_mode=document::CombineMode::Subtract;
    for(const auto& feature:{ball,cutter}){hemisphere.insert_history_entry(document::PartHistoryKind::Feature,feature.id);hemisphere.history.push_back(feature);}
    hemisphere.resolve_constructions();
    auto hemisphere_results=kernel.evaluate_history(hemisphere.kernel_operations());near(test::measured_volume(kernel,hemisphere_results.back()),2000*std::numbers::pi/3);
    state->session.commit(std::move(hemisphere),std::move(hemisphere_results));
    run(host,"shell.create",{{"faces",Json::array({face("z_min",cutter.id)})}});
    const auto& hemisphere_result=state->session.calculated_boundaries().back();near(test::measured_volume(kernel,hemisphere_result),542*std::numbers::pi/3);
    for(const double radius:{9.,10.})require(std::ranges::any_of(hemisphere_result.mesh.edges,[&](const auto& edge){
        return edge.reference.valid()&&edge.points.size()>2&&std::ranges::all_of(edge.points,[&](const auto& point){
            return std::abs(point.z)<1e-5&&std::abs(std::hypot(point.x,point.y)-radius)<1e-5;});
    }),"Shell discarded a real circular rim of a trimmed spherical face");
    // Surface extraction reuses exact topology, creates its own ancestry and
    // removes solid volume without an offset calculation or a thickness field.
    run(host,"new",{{"type","part"},{"name","surface-shell"}});state=live.open_part(live.active_document_id());
    const auto skin_box=zima::test::rectangular_commands([&](const char* n,Json a){return run(host,n,std::move(a));},
        {{"length_mm","10"},{"width_mm","10"},{"height_mm","10"},{"one_sided",true}}).data.at("container").get<std::string>();
    const auto skin_input=run(host,"shell.faces").data.at("items");
    const auto skin_id=run(host,"surface_shell.create",{{"faces",skin_input}}).data.at("container").get<std::string>();
    const auto skin_definition=*state->session.document().find_container(skin_id);
    require(skin_definition.is_surface_result()&&skin_definition.shell.thickness==0.,"Surface shell retained a wall thickness");
    near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);near(test::measured_surface_area(kernel,state->session.calculated_boundaries().back()),600);
    std::set<std::string> skin_faces;
    for(const auto& r:state->session.calculated_boundaries().back().mesh.original_references.triangle_references)if(r.owner_id==skin_id) {
        const auto parent=kernel::surface_shell_parent(r.semantic_key);
        require(r.surface_result&&parent&&parent->first==skin_box,"Surface shell lost face parent identity or yellow classification");
        skin_faces.insert(r.semantic_key);
    }
    require(skin_faces.size()==6,"Surface shell lost an original face");
    // Downstream treatments consume the actual extracted shell edges.
    const auto skin_edge=state->session.calculated_boundaries().back().mesh.edges.front().reference;
    const auto blend=run(host,"fillet.create",{{"radius_mm",1},{"routes",Json::array({Json{{"edges",Json::array({Json{{"owner",skin_edge.owner_id},{"key",skin_edge.semantic_key}}})}}})}}).data.at("container").get<std::string>();
    near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);
    require(std::ranges::all_of(state->session.calculated_boundaries().back().mesh.triangle_references,[](const auto& face){return face.surface_result;}),
        "Extracted shell Fillet lost yellow surface classification");
    run(host,"undo");require(!state->session.document().find_container(blend),"Shell Fillet Undo failed");
    run(host,"undo");near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),1000);
    run(host,"redo");require(*state->session.document().find_container(skin_id)==skin_definition,"Surface shell Redo changed definition");
    const auto skin_revision=state->session.revision();const auto* skin_cache=state->session.calculated_boundaries().data();
    require(!run(host,"surface_shell.set",{{"container",skin_id},{"faces",skin_input}}).data.at("changed").get<bool>(),"Unchanged surface shell committed");
    require(state->session.revision()==skin_revision&&state->session.calculated_boundaries().data()==skin_cache,"Unchanged surface shell recalculated");
    require(!host.execute({{"command","surface_shell.set"},{"arguments",{{"container",skin_id},{"faces",Json::array()}}}}).ok,
        "Surface shell accepted an empty face selection");
    require(state->session.revision()==skin_revision,"Rejected surface shell edit changed document");
    run(host,"surface_shell.set",{{"container",skin_id},{"faces",Json::array({skin_input.front()})}});
    near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);near(test::measured_surface_area(kernel,state->session.calculated_boundaries().back()),100);
    run(host,"save");std::vector<kernel::BodyResult> skin_saved;
    auto skin_reopened=document::PartDocument::load(directory/"surface-shell.prtz",&skin_saved);
    require(skin_reopened.find_container(skin_id)->shell.thickness==0.,"Native surface shell became a thick Shell");
    near(test::measured_volume(kernel,skin_saved.back()),0);near(test::measured_surface_area(kernel,kernel.evaluate_history(skin_reopened.kernel_operations()).back()),100);
    // Selecting both caps leaves two exact disconnected surfaces.
    Json walls=Json::array();for(const auto& entry:skin_input)
        if(entry.at("key")==face("z_max",skin_box).at("key")||entry.at("key")==face("z_min",skin_box).at("key"))walls.push_back(entry);
    run(host,"surface_shell.set",{{"container",skin_id},{"faces",walls}});
    near(test::measured_surface_area(kernel,state->session.calculated_boundaries().back()),200);near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);
    const auto removed_walls=state->session.document().find_container(skin_id)->shell.selected_faces;
    zima::test::resize_rectangular_commands([&](const char* n,Json a){return run(host,n,std::move(a));},{{"container",skin_box},{"length_mm","12"}});
    near(test::measured_surface_area(kernel,state->session.calculated_boundaries().back()),240);near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);
    require(state->session.document().find_container(skin_id)->shell.selected_faces==removed_walls,"Source edit changed extraction references");
    run(host,"new",{{"type","part"},{"name","surface-shell-sphere"}});
    zima::test::spherical_commands([&](const char* n,Json a){return run(host,n,std::move(a));},10);
    run(host,"surface_shell.create",{{"faces",run(host,"shell.faces").data.at("items")}});state=live.open_part(live.active_document_id());
    near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);near(test::measured_surface_area(kernel,state->session.calculated_boundaries().back()),400*std::numbers::pi);
    // A separate surface in the same Body keeps its original ownership.
    run(host,"new",{{"type","part"},{"name","surface-shell-mixed"}});state=live.open_part(live.active_document_id());
    auto mixed=state->session.document();auto mixed_box=zima::test::rectangular_feature(mixed,{10,10,10});
    auto unrelated=zima::test::rectangular_feature(mixed,{10,10,10});unrelated.extrusion.result_type=document::ProfileResultType::Surface;unrelated.placement.x=30;
    for(const auto& feature:{mixed_box,unrelated}){mixed.insert_history_entry(document::PartHistoryKind::Feature,feature.id);mixed.history.push_back(feature);}
    mixed.resolve_constructions();auto mixed_results=kernel.evaluate_history(mixed.kernel_operations());
    state->session.commit(std::move(mixed),std::move(mixed_results));run(host,"surface_shell.create",{{"faces",run(host,"shell.faces",{{"owner",mixed_box.id}}).data.at("items")}});
    near(test::measured_volume(kernel,state->session.calculated_boundaries().back()),0);near(test::measured_surface_area(kernel,state->session.calculated_boundaries().back()),1000);
    require(std::ranges::any_of(state->session.calculated_boundaries().back().mesh.triangle_references,[&](const auto& ref){return ref.owner_id==unrelated.id&&ref.surface_result;}),
        "Solid extraction changed unrelated surface ownership");
    // An impossible thickness retains the whole multi-solid input atomically.
    run(host,"new",{{"type","part"},{"name","shell-disconnected"}});state=live.open_part(live.active_document_id());
    auto split=state->session.document();auto first=zima::test::rectangular_feature(split,{10,10,10});
    auto second=zima::test::rectangular_feature(split,{10,10,10});second.placement.x=30;
    for(const auto& feature:{first,second}){split.insert_history_entry(document::PartHistoryKind::Feature,feature.id);split.history.push_back(feature);}
    split.resolve_constructions();
    auto split_results=kernel.evaluate_history(split.kernel_operations());state->session.commit(std::move(split),std::move(split_results));
    const auto split_revision=state->session.revision();const auto split_shape=state->session.calculated_boundaries().back().kernel_shape;
    const auto failed=run(host,"shell.create",{{"thickness_mm",6}}).data.at("container").get<std::string>();
    require(state->session.revision()==split_revision+1&&state->session.document().find_container(failed)&&
        state->session.calculated_boundaries().back().calculation_errors.contains(failed)&&
        state->session.calculated_boundaries().back().kernel_shape==split_shape,"Disconnected Shell lost its definition or preceding geometry");
    run(host,"undo");require(!state->session.document().find_container(failed),"Failed Shell Undo retained its definition");
    run(host,"redo");require(state->session.calculated_boundaries().back().calculation_errors.contains(failed),"Failed Shell Redo lost its diagnostic");

    // Copy the exact solid skin into a later editable Body. The source remains
    // a solid and source history/Body order are explicit dependencies.
    run(host,"new",{{"type","part"},{"name","surface-shell-other-body"}});
    state=live.open_part(live.active_document_id());
    const auto source_body=state->session.document().body_history.active_body_id();
    const auto source_box=test::rectangular_commands([&](const char* n,Json a){return run(host,n,std::move(a));},
        {{"length_mm","10"},{"width_mm","10"},{"height_mm","10"},{"one_sided",true}}).data.at("container").get<std::string>();
    const auto destination=run(host,"body.create",{{"name","Linked skin"}}).data.at("body").get<std::string>();
    const auto source_faces=run(host,"shell.faces",{{"source_body",source_body}}).data.at("items");
    require(source_faces.size()==6,"External solid faces were not exposed without calculation");
    Json source_walls=Json::array();for(const auto& f:source_faces)if(f.at("key")!=face("z_max",source_box).at("key")&&f.at("key")!=face("z_min",source_box).at("key"))source_walls.push_back(f);
    const auto extract=run(host,"surface_shell.create",{{"source_body",source_body},{"faces",source_walls}}).data.at("container").get<std::string>();
    const auto extraction=*state->session.document().find_container(extract);
    const auto check_branches=[&](double source_volume,double skin_area) {
        const auto& result=state->session.calculated_boundaries().back();
        require(result.calculation_errors.empty(),"External extraction calculation failed");
        near(test::measured_volume(kernel,result.body_outputs.at(source_body).get()),source_volume);
        near(test::measured_volume(kernel,result.body_outputs.at(destination).get()),0.);
        near(test::measured_surface_area(kernel,result.body_outputs.at(destination).get()),skin_area);
        near(test::measured_volume(kernel,result),source_volume);
        near(test::measured_surface_area(kernel,result),
            test::measured_surface_area(kernel,
                result.body_outputs.at(source_body).get())+skin_area);
        require(std::ranges::find(result.kernel_compound_bodies,source_body)!=
                    result.kernel_compound_bodies.end()&&
                std::ranges::find(result.kernel_compound_bodies,destination)!=
                    result.kernel_compound_bodies.end(),
            "Surface extraction in another Body changed or removed its associative source Body");
        require(std::ranges::all_of(result.body_outputs.at(destination)->mesh.triangle_references,[&](const auto& ref){return ref.owner_id==extract&&ref.surface_result;}),"Extracted surface lost native ancestry/owner");
    };
    check_branches(1000.,400.);
    const auto source_data=state->session.document().find_container(source_box)->feature_id;
    require(run(host,"shell.faces",{{"container",extract}}).data.at("total")==6,"External extraction edit listed its final surface instead of source solid");
    const auto extract_revision=state->session.revision();const auto* extract_cache=state->session.calculated_boundaries().data();
    require(!run(host,"surface_shell.set",{{"container",extract},{"source_body",source_body}}).data.at("changed").get<bool>()&&
        state->session.revision()==extract_revision&&state->session.calculated_boundaries().data()==extract_cache,"Unchanged external extraction recalculated or committed");
    for(const auto invalid:{destination,std::string("missing")}) {
        require(!host.execute({{"command","surface_shell.set"},{"arguments",{{"container",extract},{"source_body",invalid}}}}).ok,"Invalid external extraction source accepted");
        require(state->session.revision()==extract_revision&&*state->session.document().find_container(extract)==extraction,"Rejected source edit changed the document");
    }
    auto reversed=state->session.document().body_history;bool reorder_rejected=false;
    try {reversed.move_body(destination,0);}catch(const std::invalid_argument&){reorder_rejected=true;}
    require(reorder_rejected,"Dependent surface Body moved before its solid source");
    run(host,"undo");require(!state->session.document().find_container(extract),"External extraction did not Undo in one step");
    run(host,"redo");require(*state->session.document().find_container(extract)==extraction,"External extraction Redo lost source or surface identities");
    run(host,"body.suppress",{{"body",source_body},{"suppressed",true}});
    const auto& suppressed_result=state->session.calculated_boundaries().back();
    require(suppressed_result.body_outputs.contains(source_body)&&
            suppressed_result.body_outputs.contains(destination)&&
            std::ranges::find(suppressed_result.kernel_compound_bodies,
                source_body)==suppressed_result.kernel_compound_bodies.end()&&
            std::ranges::find(suppressed_result.kernel_compound_bodies,
                destination)!=suppressed_result.kernel_compound_bodies.end(),
        "Suppressing a source Body removed or suppressed its dependent surface Body");
    near(test::measured_surface_area(kernel,
        suppressed_result.body_outputs.at(destination).get()),400.);
    run(host,"save");
    std::vector<kernel::BodyResult> suppressed_cache;
    const auto suppressed_reopened=document::PartDocument::load(
        directory/"surface-shell-other-body.prtz",&suppressed_cache);
    require(suppressed_reopened.body_history.find(source_body)->suppressed&&
            !suppressed_cache.empty()&&
            suppressed_cache.back().body_outputs.contains(source_body)&&
            suppressed_cache.back().body_outputs.contains(destination)&&
            std::ranges::find(suppressed_cache.back().kernel_compound_bodies,
                source_body)==suppressed_cache.back().kernel_compound_bodies.end()&&
            std::ranges::find(suppressed_cache.back().kernel_compound_bodies,
                destination)!=suppressed_cache.back().kernel_compound_bodies.end(),
        "Suppressed source and active dependent surface did not survive save/reopen");
    run(host,"undo");
    require(!state->session.document().body_history.find(source_body)->suppressed,
        "Source Body suppression Undo failed");
    run(host,"redo");
    require(state->session.document().body_history.find(source_body)->suppressed&&
            state->session.calculated_boundaries().back().body_outputs.contains(destination),
        "Source Body suppression Redo lost its dependent surface");
    run(host,"body.suppress",{{"body",source_body},{"suppressed",false}});
    check_branches(1000.,400.);
    run(host,"body.activate",{{"body",source_body}});
    test::resize_rectangular_commands([&](const char* n,Json a){return run(host,n,std::move(a));},{{"container",source_box},{"length_mm","12"}});
    check_branches(1200.,440.);
    require(state->session.document().find_container(source_box)->feature_id==source_data&&*state->session.document().find_container(extract)==extraction,"Source edit changed linked identity");
    run(host,"save");std::vector<kernel::BodyResult> linked_saved;
    auto linked_reopened=document::PartDocument::load(directory/"surface-shell-other-body.prtz",&linked_saved);
    require(*linked_reopened.find_container(extract)==extraction,"Native file lost external extraction source");
    const auto linked_regenerated=kernel.evaluate_history_incremental(linked_reopened.kernel_operations(),linked_saved);
    require(linked_regenerated.back().calculation_errors.empty(),"External extraction regeneration failed");
    near(test::measured_volume(kernel,linked_regenerated.back().body_outputs.at(source_body).get()),1200.);
    near(test::measured_surface_area(kernel,linked_regenerated.back().body_outputs.at(destination).get()),440.);
    require(!linked_saved.back().body_boundaries.at(source_body).back().kernel_faces.empty(),"Retained source solid lacks persisted native topology");
    for(const bool rotate:{false,true}) {
        auto positioned=linked_reopened;auto graph=positioned.body_history;
        for(const auto& id:{source_body,destination}) {
            auto body=*graph.find(id);auto& p=body.scope.placement;p.references.clear();
            p.x=id==source_body?17.:-11.;p.y=id==source_body?-9.:21.;p.z=id==source_body?4.:8.;
            if(rotate){p.rotation_x=p.absolute_rotation_x=id==source_body?23.:-15.;p.rotation_z=p.absolute_rotation_z=id==source_body?41.:19.;}
            graph.update_body(body);
        }
        positioned.set_body_history(graph);
        const auto result=workspace::calculate_part_with_resolved_references(kernel,positioned,&linked_saved);
        require(result.back().calculation_errors.empty(),"Linked surface failed after source/target Body placement");
        const auto& solid=result.back().body_outputs.at(source_body)->mesh;
        const auto& skin=result.back().body_outputs.at(destination)->mesh;
        near(test::measured_surface_area(kernel,result.back().body_outputs.at(destination).get()),440.);
        for(const auto& point:skin.vertices)require(std::ranges::any_of(solid.vertices,[&](const auto& original){
            return std::hypot(point.x-original.x,point.y-original.y,point.z-original.z)<1e-7;
        }),"Linked surface applies a Body transform twice or loses source placement");
        require(*positioned.find_container(extract)==extraction,"Body placement changed linked native identity");
    }
    auto suppressed=linked_reopened;suppressed.find_container(source_box)->suppressed=true;
    const auto missing_input=workspace::calculate_part_with_resolved_references(kernel,suppressed,&linked_saved);
    require(suppressed.find_container(extract)&&missing_input.back().calculation_errors.contains(extract),"Suppressed source aborts the Part or loses dependent definition/error");
    const auto frozen_surface=state->session.calculated_boundaries().back().
        body_outputs.at(destination)->kernel_shape;
    run(host,"body.activate",{{"body",destination}});
    const auto deleted=host.execute({{"command","history.delete"},
        {"arguments",{{"object",source_body}}}});
    require(!deleted.ok&&deleted.code=="calculation_errors",
        "Deleting a referenced source Body did not retain a repairable diagnostic");
    const auto& dead=state->session.calculated_boundaries().back();
    require(!state->session.document().body_history.find(source_body)&&
            state->session.document().find_container(extract)&&
            state->session.document().find_container(extract)->shell.source_body.empty()&&
            state->session.document().removed_reference_states.contains(extract)&&
            dead.body_outputs.contains(destination)&&
            dead.body_outputs.at(destination)->kernel_shape==frozen_surface&&
            dead.calculation_errors.contains(extract),
        "Deleting a source Body removed or recalculated its dead dependent surface");
    run(host,"save");
    std::vector<kernel::BodyResult> dead_cache;
    const auto dead_reopened=document::PartDocument::load(
        directory/"surface-shell-other-body.prtz",&dead_cache);
    require(dead_reopened.find_container(extract)&&
            dead_reopened.removed_reference_states.contains(extract)&&
            !dead_cache.empty()&&dead_cache.back().body_outputs.contains(destination)&&
            dead_cache.back().body_outputs.at(destination)->kernel_shape==frozen_surface,
        "Dead dependent surface did not survive save/reopen");
    run(host,"undo");
    check_branches(1200.,440.);
    require(state->session.document().find_container(extract)->shell.source_body==source_body,
        "Source Body deletion Undo did not restore the associative surface link");
    const auto redone=host.execute({{"command","redo"},{"arguments",Json::object()}});
    require(redone.ok&&!state->session.document().body_history.find(source_body)&&
            state->session.calculated_boundaries().back().body_outputs.at(destination)->kernel_shape==frozen_surface,
        "Source Body deletion Redo did not restore the dead surface");
}
}
namespace {
void verify_disconnected(const kernel::OcctKernel& kernel,fs::path directory) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings settings;settings.templates={fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return settings;};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","disconnected-shell"}});
    auto* state=live.open_part(live.active_document_id());
    auto part=state->session.document();std::vector<std::string> boxes;
    for(int i=0;i<3;++i) {
        auto box=test::rectangular_feature(part,{20,16,12});box.placement.x=50*i;
        boxes.push_back(box.id);part.insert_history_entry(document::PartHistoryKind::Feature,box.id);part.history.push_back(box);
    }
    part.resolve_constructions();auto input=kernel.evaluate_history(part.kernel_operations());
    near(test::measured_volume(kernel,input.back()),3*3840);state->session.commit(part,input);
    const auto face=[&](int i,const char* side="z_max") {
        return Json{{"owner",boxes[i]},{"key",test::profile_key(part,boxes[i],side)}};
    };
    const auto check=[&](double volume) {
        const auto& result=state->session.calculated_boundaries().back();
        require(result.calculation_errors.empty(),"Disconnected Shell retained a calculation error");near(test::measured_volume(kernel,result),volume);
    };
    const auto untouched=[&](int i) {
        const auto collect=[&](const kernel::ViewerMesh& mesh) {
            std::set<std::string> values;
            for(const auto& edge:mesh.edges)if(edge.reference.owner_id==boxes[i]) {
                std::string value=edge.reference.semantic_key;
                for(const auto& p:edge.points)value+='|'+std::to_string(p.x)+','+std::to_string(p.y)+','+std::to_string(p.z);
                values.insert(std::move(value));
            }return values;
        };
        const auto before=collect(input.back().mesh),after=collect(state->session.calculated_boundaries().back().mesh);
        require(!before.empty()&&before==after,"Shell changed an unselected solid's exact edge geometry or references");
    };
    const auto first=run(host,"shell.create",{{"faces",Json::array({face(0)})}}).data.at("container").get<std::string>();
    check(1068+2*3840);untouched(1);untouched(2);
    const auto original=*state->session.document().find_container(first);
    run(host,"undo");check(3*3840);run(host,"redo");check(1068+2*3840);
    require(*state->session.document().find_container(first)==original,"Disconnected Shell Undo/Redo changed its definition");
    const auto revision=state->session.revision();const auto* cache=state->session.calculated_boundaries().data();
    require(!run(host,"shell.set",{{"container",first},{"faces",Json::array({face(0)})}}).data.at("changed").get<bool>(),"Unchanged disconnected Shell committed");
    require(state->session.revision()==revision&&state->session.calculated_boundaries().data()==cache,"Unchanged disconnected Shell recalculated");
    for(const bool reverse:{false,true}) {
        const auto faces=reverse?Json::array({face(1),face(0)}):Json::array({face(0),face(1)});
        run(host,"shell.set",{{"container",first},{"faces",faces}});check(2*1068+3840);untouched(2);
    }
    run(host,"shell.set",{{"container",first},{"faces",Json::array({face(1)})}});check(1068+2*3840);untouched(0);untouched(2);
    run(host,"shell.set",{{"container",first},{"faces",Json::array({face(0),face(0,"z_min"),face(1)})}});check(816+1068+3840);untouched(2);
    run(host,"shell.set",{{"container",first},{"faces",Json::array({face(0)})}});
    const auto second=run(host,"shell.create",{{"faces",Json::array({face(1)})}}).data.at("container").get<std::string>();
    check(2*1068+3840);untouched(2);run(host,"undo");check(1068+2*3840);run(host,"redo");check(2*1068+3840);
    run(host,"save");std::vector<kernel::BodyResult> stored;
    auto reopened=document::PartDocument::load(directory/"disconnected-shell.prtz",&stored);
    require(reopened.find_container(second)&&reopened.find_container(first),"Native reopen lost consecutive disconnected Shells");
    const auto cold=kernel.evaluate_history(reopened.kernel_operations());near(test::measured_volume(kernel,cold.back()),2*1068+3840);
    const auto identities=[](const kernel::BodyResult& result) {
        std::set<std::pair<std::string,std::string>> values;
        for(const auto& face:result.mesh.triangle_references)values.emplace(face.owner_id,face.semantic_key);
        for(const auto& edge:result.mesh.edges)values.emplace(edge.reference.owner_id,edge.reference.semantic_key);
        for(const auto& point:result.mesh.points)values.emplace(point.reference.owner_id,point.reference.semantic_key);
        return values;
    };
    require(identities(cold.back())==identities(stored.back()),"Disconnected Shell cold regeneration changed native reference identities");
    run(host,"undo");run(host,"shell.set",{{"container",first},{"faces",Json::array()}});check(3*1320);
    run(host,"shell.set",{{"container",first},{"thickness_mm",2}});check(3*2304);
    std::cout<<"Disconnected Shell: one/multiple/opposite openings, reversed order, untouched solids, consecutive Shells, closed walls, edits, no-op, Undo/Redo and cold identities passed\n";
}
void verify_supplied(const kernel::OcctKernel& kernel,const fs::path& directory) {
    const auto source=std::getenv("ZIMA_VERIFY_MULTISOLID_SHELL_FILE");if(!source)return;
    const auto path=fs::u8path(source);std::vector<kernel::BodyResult> cached;
    const auto same_volume=[](double actual,double expected) {
        require(std::isfinite(actual)&&std::abs(actual-expected)<=std::max(1e-5,std::abs(expected)*1e-10),
            "Supplied Shell cold volume differs from saved geometry");
    };
    auto part=document::PartDocument::load(path,&cached);
    require(!part.history.empty()&&!cached.empty(),"Supplied Part has no calculated input");
    if(part.history.back().feature_kind!=document::FeatureKind::Shell) {
        const auto& mesh=cached.back().mesh;double bottom=std::numeric_limits<double>::infinity();
        for(const auto& point:mesh.vertices)bottom=std::min(bottom,point.z);
        std::map<std::pair<std::string,std::string>,kernel::FaceReference> unique;
        for(std::size_t triangle=0;triangle<mesh.triangle_references.size();++triangle) {
            bool planar=true;for(int i=0;i<3;++i)planar=planar&&std::abs(mesh.vertices.at(mesh.triangles.at(triangle*3+i)).z-bottom)<1e-6;
            const auto& face=mesh.triangle_references[triangle];
            if(planar&&face.valid())unique.emplace(std::pair{face.owner_id,face.semantic_key},face);
        }
        auto shell=document::PartDocument::create_shell_container();
        for(const auto& [id,face]:unique)shell.shell.selected_faces.push_back(face);
        part.insert_history_entry(document::PartHistoryKind::Feature,shell.id);part.history.push_back(shell);
    }
    const auto faces=part.history.back().shell.selected_faces;require(faces.size()>1,"Supplied Shell needs multiple opening faces");
    for(std::size_t count=1;count<=faces.size();++count)for(const double thickness:{1.,3.,5.}) {
        auto edited=part;edited.history.back().shell.thickness=thickness;
        edited.history.back().shell.selected_faces.assign(faces.begin(),faces.begin()+count);
        const auto result=kernel.evaluate_history(edited.kernel_operations());
        const auto result_volume=test::measured_volume(kernel,result.back());
        const auto input_volume=test::measured_volume(kernel,result[result.size()-2]);
        require(result.back().calculation_errors.empty()&&result_volume>0&&result_volume<input_volume,
            "Supplied skeleton Shell failed one/multiple-solid opening calculation");
        const auto copy=directory/("supplied-shell-"+std::to_string(count)+"-"+std::to_string(int(thickness))+".prtz");
        edited.save(copy,result);std::vector<kernel::BodyResult> saved;const auto reopened=document::PartDocument::load(copy,&saved);
        require(reopened.history.back().shell==edited.history.back().shell,"Supplied Shell native reopen changed its definition");
        same_volume(test::measured_volume(kernel,saved.back()),result_volume);
        const auto cold=kernel.evaluate_history(reopened.kernel_operations());same_volume(test::measured_volume(kernel,cold.back()),result_volume);
        std::cout<<"Supplied skeleton openings="<<count<<" thickness="<<thickness<<" volume="<<result_volume<<" passed\n";
    }
}
}
int main(){try {
    kernel::OcctKernel kernel;const auto root=fs::canonical(fs::temp_directory_path());const auto directory=root/("zima-shell-commands-"+document::PartDocument::create_default().document_id);
    if(const auto* assets=std::getenv("ZIMA_INFILL_CHECK_FACTORY")){
        std::size_t count{};
        for(const auto& item:fs::recursive_directory_iterator(fs::u8path(assets))){
            const auto suffix=item.path().extension();
            if(suffix!=".prtz"&&suffix!=".frmz"&&suffix!=".tblz"&&suffix!=".symz")continue;
            try{
                const auto part=document::PartDocument::load(item.path());
                require(std::ranges::none_of(part.history,[](const auto& c){
                    return c.feature_kind==document::FeatureKind::Infill;
                }),"Unexpected infill in existing factory asset");
                ++count;
            }catch(...){std::cerr<<item.path()<<std::endl;throw;}
        }
        require(count>0,"No factory Parts found");
        std::cout<<"Loaded "<<count<<" factory Parts without infill\n";return 0;
    }
    if(const auto* out=std::getenv("ZIMA_INFILL_EXAMPLES")){infill_examples(kernel,fs::u8path(out));return 0;}
    require(fs::create_directory(directory),"Cannot create test directory");verify(kernel,directory);
    verify_disconnected(kernel,directory);verify_supplied(kernel,directory);
    require(directory.parent_path()==root,"Unexpected cleanup path");fs::remove_all(directory);
    std::cout<<"Shell commands: independent wall volumes, real input faces, multiple bodies, history, locks, Undo and native round trip passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
