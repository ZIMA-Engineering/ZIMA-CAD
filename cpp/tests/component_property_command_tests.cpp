#include "profile_command_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include "body_measurement_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/component_properties.hpp>
#include <zima/workspace/component_visibility.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/component_source.hpp>
#include <zima/assembly/component_placement_context.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <chrono>
#include <iostream>
#include <algorithm>
#include <array>
#include <cmath>
using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
void near(double actual,double expected){if(std::abs(actual-expected)>1e-6)throw std::runtime_error("Expected "+std::to_string(expected)+", got "+std::to_string(actual));}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",args}});
    if(!result.ok)throw std::runtime_error(std::string(name)+" "+args.dump()+": "+result.code+": "+result.message);return result;
}
void verify_authored_plane_chain(const fs::path& dir) {
    auto part=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();
    auto plane=document::PartDocument::create_feature_container(sketch.id);
    plane.feature.type=document::FeatureType::Plane;plane.feature.profile_plane_offset=7;
    plane.placement.x=11;plane.placement.y=-3;plane.placement.z=2;
    sketch.owner_container_id=plane.id;sketch.plane_auto=false;
    part.history.push_back(plane);part.sketches.push_back(sketch);
    part.insert_history_entry(document::PartHistoryKind::Feature,plane.id);part.resolve_constructions();
    kernel::OcctKernel plane_kernel;
    const auto calculated=plane_kernel.evaluate_history(part.kernel_operations());
    const auto source=dir/"authored-plane.prtz";part.save(source,calculated);
    const auto packet=document::component_source(part,calculated);
    auto group=assembly::AssemblyDocument::create_default();
    constexpr std::size_t count=64;
    std::vector<std::string> ids;
    for(std::size_t i=0;i<count;++i) {
        auto component=assembly::AssemblyDocument::create_part_occurrence("Plane",part.document_id,source,packet);
        ids.push_back(component.occurrence_id);component.placement.z=-static_cast<double>(i);
        group.components.push_back(std::move(component));
    }
    const auto reference=[&](std::size_t index) {
        return assembly::MateReference{assembly::MateReferenceKind::Face,assembly::InstancePath{{ids[index]}},plane.id,"plane"};
    };
    for(std::size_t i=0;i+1<count;++i) {
        assembly::ComponentPlacementReference row;row.component_reference=reference(i);
        row.target_reference=reference(i+1);row.offset=2;group.components[i].placement_references={row};
    }
    group.components.back().grounded=true;group.components.back().placement.z=10;
    const auto verify=[&](const assembly::AssemblyDocument& doc,double base) {
        for(std::size_t i=0;i<count;++i) {
            const auto* component=doc.find_occurrence(ids[i]);
            require(component&&component->placement_valid,"Authored Plane chain became unresolved");
            near(component->placement.z,base+2.*(count-1-i));
            const auto resolved=doc.resolve_plane(reference(i));
            require(resolved.status==assembly::MateStatus::Valid,"Authored Plane lost exact support");
        }
    };
    const auto calls=kernel::body_calculation_count.load();
    const auto start=std::chrono::steady_clock::now();group.calculate_placement_references();verify(group,10);
    std::cout<<"64 authored Plane followers: "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms\n";
    std::reverse(group.components.begin(),group.components.end());
    group.find_occurrence(ids.back())->placement.z=27;group.calculate_placement_references();verify(group,27);
    const auto file=dir/"authored-plane-chain.asmz";group.save(file);
    auto reopened=assembly::AssemblyDocument::load(file);reopened.calculate_placement_references();verify(reopened,27);
    const auto saved=reopened;
    {
        assembly::ComponentPlacementContext context(reopened);
        auto preview=reopened;preview.find_occurrence(ids[32])->placement_references[0].offset=5;
        require(context.matches(preview)&&context.solve(preview,ids[32],false)==1,"Drag preview visited unrelated components");
        for(std::size_t i=0;i<count;++i)if(i!=32)
            require(preview.find_occurrence(ids[i])->placement==saved.find_occurrence(ids[i])->placement,"Drag preview moved a follower");
        auto full=preview;full.calculate_placement_references();
        require(context.solve(preview,ids[32])==33,"Release did not visit exactly the affected dependency branch");
        for(const auto& item:preview.components)require(item.placement==full.find_occurrence(item.occurrence_id)->placement,
            "Dependency-context solve differs from complete calculation");
        auto stale=preview;stale.find_occurrence(ids[32])->placement_references[0].target_reference.semantic_key="changed";
        require(!context.matches(stale),"Changed reference did not invalidate the dependency context");
        stale=preview;stale.components[0].calculated_source=kernel::BodyResult(stale.components[0].calculated_source.get());
        require(!context.matches(stale),"Changed source packet did not invalidate the dependency context");
    }
    reopened.find_occurrence(ids[count-2])->placement_references[0].target_reference.semantic_key="missing-plane";
    reopened.find_occurrence(ids.back())->placement.z=50;reopened.calculate_placement_references();
    for(std::size_t i=0;i+1<count;++i) {
        require(!reopened.find_occurrence(ids[i])->placement_valid,"Missing Plane did not invalidate its followers");
        require(reopened.find_occurrence(ids[i])->placement==saved.find_occurrence(ids[i])->placement,
            "Missing Plane moved a dependent component away from its last valid frame");
    }
    reopened.save(file);reopened=assembly::AssemblyDocument::load(file);
    require(!reopened.find_occurrence(ids.front())->placement_valid,"Unresolved placement did not persist");
    reopened.find_occurrence(ids[count-2])->placement_references[0].target_reference.semantic_key="plane";
    reopened.calculate_placement_references();verify(reopened,50);
    require(kernel::body_calculation_count.load()==calls,"Authored Plane placement regenerated material geometry");
    workspace::Workspace live;live.add_part(part,calculated,source);live.add_assembly(saved);live.activate(saved.document_id);
    auto* state=live.open_assembly(saved.document_id);
    const auto edit=workspace::prepare_component_edit(live,saved.document_id,ids.front());
    auto value=edit.initial;value.references[0].target_reference.semantic_key="missing-plane";
    workspace::ModelingConfirmation confirmation;const auto revision=state->session.revision();
    const auto submit=[&](bool failure) {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,saved.document_id);bool rejected{};
        try{static_cast<void>(workspace::commit_component_properties(live,edit,value));}catch(const std::exception&){rejected=true;}
        require(rejected==failure&&attempt.failed()==failure,"Placement first/second OK contract failed");
    };
    submit(true);require(state->session.revision()==revision,"First failed placement OK changed history");
    value.references[0].offset=3;submit(true); // A changed draft must require a new acknowledgement.
    confirmation.clear();submit(true); // Cancel discards the acknowledgement.
    submit(false);require(state->session.revision()==revision+1,"Second placement OK did not create exactly one Undo step");
    require(!state->session.document().find_occurrence(ids.front())->placement_valid&&
        state->session.document().find_occurrence(ids.front())->placement==saved.find_occurrence(ids.front())->placement,
        "Acknowledged placement did not retain the last valid frame");
    require(state->session.undo()&&state->session.document().find_occurrence(ids.front())->placement_valid,"Unresolved placement Undo failed");
    require(state->session.redo()&&!state->session.document().find_occurrence(ids.front())->placement_valid,"Unresolved placement Redo failed");
    const auto repair=workspace::prepare_component_edit(live,saved.document_id,ids.front());
    auto repaired=repair.initial;repaired.references[0].target_reference.semantic_key="plane";
    require(workspace::commit_component_properties(live,repair,repaired)&&state->session.document().find_occurrence(ids.front())->placement_valid,
        "Replacing the missing Plane did not repair the placement");
}
void verify(const kernel::OcctKernel& kernel,fs::path dir) {
    workspace::Workspace live;bool editing=false;command_host::Options options;
    options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    options.interaction=[&]{command_host::Interaction value;value.editing=editing;return value;};
    command_host::Host host(live,kernel,dir,options);
    run(host,"new",{{"type","part"},{"name","source"}});const auto source=live.active_document_id();
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","20"},{"height_mm","30"}}).data.at("container").get<std::string>();run(host,"save");
    const auto source_revision=live.open_part(source)->session.revision();
    run(host,"new",{{"type","assembly"},{"name","properties"}});const auto id=live.active_document_id();
    const auto first=run(host,"component.insert",{{"source",source}}).data.at("occurrence").get<std::string>();
    const auto second=run(host,"component.insert",{{"source",source}}).data.at("occurrence").get<std::string>();
    const auto path=[](const std::string& occurrence){return assembly::InstancePath{}.child(occurrence).encoded();};
    const auto set=[&](const std::string& occurrence,Json value){value["instance_path"]=path(occurrence);return run(host,"component.set",std::move(value));};
    const auto get=[&](const std::string& occurrence){return run(host,"component.get",{{"instance_path",path(occurrence)}}).data;};
    const auto current=[&](const std::string& occurrence)->const assembly::PartOccurrence&{return *live.open_assembly(id)->session.document().find_occurrence(occurrence);};
    const auto original=current(second).calculated_source;
    const auto rejected=[&](Json args,const std::string& code=std::string{}) {
        if(!args.contains("instance_path"))args["instance_path"]=path(second);
        const auto revision=live.open_assembly(id)->session.revision(),generation=live.open_assembly(id)->session.data_generation();
        const auto before=workspace::component_properties(current(second));const auto packet=current(second).calculated_source;
        const auto result=host.execute({{"command","component.set"},{"arguments",args}});
        require(!result.ok,"Invalid component property command accepted");
        if(!code.empty()&&result.code!=code)throw std::runtime_error("Expected error "+code+", got "+result.code+": "+result.message);
        require(live.open_assembly(id)->session.revision()==revision&&live.open_assembly(id)->session.data_generation()==generation&&
            workspace::component_properties(current(second))==before&&current(second).calculated_source.shares_with(packet),("Rejected properties changed document/packet: "+args.dump()+" code="+result.code+" rev="+std::to_string(revision)+"->"+std::to_string(live.open_assembly(id)->session.revision())+" gen="+std::to_string(generation)+"->"+std::to_string(live.open_assembly(id)->session.data_generation())).c_str());
    };
    set(first,{{"grounded",false},{"placement",{{"x_mm",10},{"y_mm",11},{"z_mm",12}}}});set(first,{{"grounded",true}});
    set(second,{{"name","Druhý šroub"},{"visible",false},{"placement",{{"x_mm",40},{"y_mm",20},{"z_mm",30}}}});
    require(current(second).name=="Druhý šroub"&&!current(second).visible&&current(first).visible,"Occurrence properties leaked to another instance");
    require(current(second).calculated_source.shares_with(original),"Properties recalculated source geometry");
    run(host,"undo");require(current(second).visible,"Property patch did not undo together");run(host,"redo");
    {
        const auto before=live.open_assembly(id)->session.document().serialized();
        const auto calls=kernel::body_calculation_count.load();
        require(workspace::show_all_components(live,id),"Show all did not restore a hidden component");
        require(current(first).visible&&current(second).visible&&current(second).calculated_source.shares_with(original),
            "Show all did not retain the shared source");
        const auto shown=live.open_assembly(id)->session.document().serialized();
        const auto shown_revision=live.open_assembly(id)->session.revision();
        require(!workspace::show_all_components(live,id)&&live.open_assembly(id)->session.revision()==shown_revision,
            "Repeated Show all created an Undo step");
        run(host,"undo");require(live.open_assembly(id)->session.document().serialized()==before,"Show all Undo lost definition data");
        run(host,"redo");require(live.open_assembly(id)->session.document().serialized()==shown,"Show all Redo lost definition data");
        const auto file=dir/"show-all.asmz";live.open_assembly(id)->session.document().save(file);
        require(assembly::AssemblyDocument::load(file).find_occurrence(second)->visible,"Show all did not survive native reopen");
        run(host,"undo");
        require(kernel::body_calculation_count.load()==calls,"Show all calculated geometry");
    }
    const auto revision=live.open_assembly(id)->session.revision(),generation=live.open_assembly(id)->session.data_generation();
    require(!set(second,{{"name","Druhý šroub"}}).data.at("changed").get<bool>()&&live.open_assembly(id)->session.revision()==revision&&
        live.open_assembly(id)->session.data_generation()==generation,"No-op properties changed history");
    set(second,{{"visible",true}});
    const auto ref=[&](const std::string& occurrence,const std::string& owner,const std::string& key){return Json{{"instance_path",occurrence.empty()?"":path(occurrence)},{"owner",owner},{"key",key}};};
    const auto row=[&](const char* kind,const char* key,double offset=0){return Json{{"kind",kind},{"component",ref(second,source+":origin",key)},
        {"target",ref(first,source+":origin",key)},{"offset",offset}};};
    auto plane=row("plane_coincident","origin:plane:xy",7);
    set(second,{{"placement_references",Json::array({plane})}});near(current(second).placement.z,19);near(current(second).placement.x,40);
    require(live.open_assembly(id)->session.document().remaining_degrees_of_freedom(second)==3,"Plane mate did not constrain expected freedoms");
    rejected({{"placement",{{"z_mm",20}}}},"constrained_coordinate");
    run(host,"value_lock.set",{{"object",second},{"key","placement:x"},{"locked",true}});
    rejected({{"placement",{{"x_mm",41}}}},"value_locked");
    run(host,"value_lock.set",{{"object",second},{"key","placement:x"},{"locked",false}});
    set(second,{{"placement",{{"x_mm",41}}}});near(current(second).placement.z,19);
    plane["offset"]=9;plane["locked"]=true;plane["lower_limit"]=-5;plane["upper_limit"]=20;
    set(second,{{"placement_references",Json::array({plane})}});near(current(second).placement.z,21);
    plane["offset"]=14;rejected({{"placement_references",Json::array({plane})}},"value_locked");
    plane["locked"]=false;set(second,{{"placement_references",Json::array({plane})}});near(current(second).placement.z,26);
    plane["offset"]=25;rejected({{"placement_references",Json::array({plane})}},"invalid_arguments");
    plane["offset"]=14;plane["lower_limit"]=21;rejected({{"placement_references",Json::array({plane})}},"invalid_arguments");
    auto angle=row("plane_angle","origin:plane:xy",30);set(second,{{"placement_references",Json::array({angle})}});
    near(*live.open_assembly(id)->session.document().measure_placement_reference(current(second).placement_references.front()),30);
    angle["flip"]=true;set(second,{{"placement_references",Json::array({angle})}});
    near(*live.open_assembly(id)->session.document().measure_placement_reference(current(second).placement_references.front()),30);
    auto axis=row("axis_coincident","origin:axis:z");axis["lower_limit"]=-5;axis["upper_limit"]=5;set(second,{{"placement_references",Json::array({axis})}});
    near(current(second).placement.x,10);near(current(second).placement.y,11);
    require(current(second).placement_references.front().offset_locked,"New coincidence must retain the same zero lock as GUI");
    require(live.open_assembly(id)->session.document().remaining_degrees_of_freedom(second)==2,"Axis mate freedoms are wrong");
    set(second,{{"placement",{{"z_mm",40}}}});near(current(second).placement.z,40);
    auto point=row("point_coincident","origin:point");point["lower_limit"]=-2;point["upper_limit"]=0;point["flip"]=true;set(second,{{"placement_references",Json::array({point})}});
    near(current(second).placement.x,10);near(current(second).placement.y,11);near(current(second).placement.z,12);
    rejected({{"placement",{{"x_mm",11}}}},"constrained_coordinate");
    set(second,{{"placement_references",Json::array()},{"placement",{{"rotation_x_deg",0},{"rotation_y_deg",0},{"rotation_z_deg",0}}}});
    const auto z_min_key=test::profile_key(live.open_part(source)->session.document(),box,"z_min");
    const auto z_max_key=test::profile_key(live.open_part(source)->session.document(),box,"z_max");
    {
        const auto calls=kernel::body_calculation_count.load();
        const auto& part=live.open_part(source)->session.document();
        const auto key=[&](const std::string& selector){return test::profile_key(part,box,selector);};
        const auto mixed=[&](Json point,Json support,const char* kind) {
            point["kind"]="point";support["kind"]=kind;
            return Json{{"kind","point_coincident"},{"component",point},{"target",support}};
        };
        const auto zero=ref(second,source+":origin","origin:point");
        const auto& session=live.open_assembly(id)->session;
        const auto apply=[&](const Json& r){set(second,{{"placement_references",Json::array({r})}});};
        const auto reset=[&](double x,double y,double z){
            set(second,{{"placement_references",Json::array()}});
            set(second,{{"placement",{{"x_mm",x},{"y_mm",y},{"z_mm",z}}}});
        };
        reset(53,12,39);
        const auto axis_contact=mixed(zero,ref(first,source+":origin","origin:axis:x"),"axis");
        apply(axis_contact);
        near(current(second).placement.x,53);near(current(second).placement.y,11);near(current(second).placement.z,12);
        require(session.document().remaining_degrees_of_freedom(second)==4,"Point on axis should permit sliding and three rotations");
        near(session.document().component_drag_translation(second,{300,100,0}).x,300);
        const auto edge=key("edge:x_min:y_min:z_max--x_max:y_min:z_max");
        apply(mixed(zero,ref(first,box,edge),"axis"));
        near(current(second).placement.x,15);near(current(second).placement.y,1);near(current(second).placement.z,27);
        near(session.document().component_drag_translation(second,{32,0,0}).x,0);
        near(session.document().component_drag_translation(second,{-32,4,0}).x,-10);
        near(session.document().component_drag_translation(second,{-2,0,0}).x,-2);
        auto reverse=mixed(ref(first,source+":origin","origin:point"),ref(second,box,edge),"axis");
        std::swap(reverse["component"],reverse["target"]);apply(reverse);
        near(current(second).placement.y,21);near(current(second).placement.z,-3);
        reset(29,13,38);
        const auto face=mixed(zero,ref(first,box,z_max_key),"face");
        apply(face);
        near(current(second).placement.x,15);near(current(second).placement.y,13);near(current(second).placement.z,27);
        require(session.document().remaining_degrees_of_freedom(second)==5,"Planar stop prevented inward motion");
        near(session.document().component_drag_translation(second,{-2,0,6}).x,-2);
        near(session.document().component_drag_translation(second,{0,20,6}).y,8);
        auto sketch_doc=session.document();
        auto sketch=sketcher::Sketch::create_default();
        const auto segment=sketch.add_segment(2.,2.,8.,2.);
        sketch_doc.insert_sketch(sketch);
        auto* moving=sketch_doc.find_occurrence(second);
        auto& support=moving->placement_references.front().target_reference;
        support={assembly::MateReferenceKind::Axis,{},sketch.id,"segment:"+segment};
        sketch_doc.calculate_placement_references();
        moving=sketch_doc.find_occurrence(second);
        require(moving->placement_valid,"Sketch segment contact unresolved");
        near(moving->placement.x,8);near(moving->placement.y,2);near(moving->placement.z,0);
        const auto retained=moving->placement;
        moving->placement_references.front().target_reference.semantic_key="segment:missing";
        sketch_doc.calculate_placement_references();
        moving=sketch_doc.find_occurrence(second);
        require(!moving->placement_valid&&moving->placement==retained,"Lost segment moved the component");
        reset(10,11,12);
        const auto vertex=[&](const std::string& location){return ref(second,box,key("vertex:"+location));};
        auto contacts=Json::array({
            mixed(vertex("x_min:y_max:z_max"),ref(first,box,key("x_min")),"face"),
            mixed(vertex("x_min:y_min:z_max"),ref(first,box,key("y_min")),"face"),
            mixed(vertex("x_max:y_min:z_min"),ref(first,box,z_min_key),"face")});
        set(second,{{"placement_references",contacts}});
        require(session.document().remaining_degrees_of_freedom(second)==3,"Three independent point-plane constraints should leave three freedoms");
        const auto corner=key("vertex:x_min:y_min:z_min");
        contacts.push_back(mixed(ref(second,box,corner),ref(first,box,corner),"point"));
        set(second,{{"placement_references",contacts}});
        const auto complete=current(second).placement_references;
        require(complete.size()==4&&session.document().remaining_degrees_of_freedom(second)==0,"Fourth contact did not finish placement");
        const auto file=dir/"four-contacts.asmz";
        session.document().save(file);
        auto reopened=assembly::AssemblyDocument::load(file);
        reopened.calculate_placement_references();
        require(reopened.find_occurrence(second)->placement_valid&&reopened.find_occurrence(second)->placement_references==complete&&
            reopened.remaining_degrees_of_freedom(second)==0,"Four contact placement was lost on reload");
        run(host,"undo");require(current(second).placement_references.size()==3,"Fourth row Undo failed");
        run(host,"redo");require(current(second).placement_references==complete,"Fourth row Redo failed");
        auto impossible=face;impossible["target"]["key"]=z_min_key;
        rejected({{"placement_references",Json::array({face,impossible})}});
        reset(10,11,12);
        require(kernel::body_calculation_count.load()==calls,"Point support edit recalculated material");
    }
    Json faces={{"kind","plane_coincident"},{"component",ref(second,box,z_min_key)},{"target",ref(first,box,z_max_key)},{"offset",3},{"flip",true}};
    set(second,{{"placement_references",Json::array({faces})}});near(current(second).placement.z,45);
    const auto rows=get(second).at("placement_references");set(second,{{"placement_references",rows}});
    require(current(second).placement_references.front().component_reference.owner_id==box,"Original geometry was replaced with result topology");
    const auto row_id=current(second).placement_references.front().id;
    require(rows.at(0).at("id")==row_id,"Component inspection omitted placement-row identity");
    const auto row_revision=live.open_assembly(id)->session.revision();
    require(!set(second,{{"placement_references",rows}}).data.at("changed").get<bool>()&&
        live.open_assembly(id)->session.revision()==row_revision,"Unchanged reference rows created an Undo step");
    auto replacement=rows;replacement.at(0)["target"]["key"]=z_min_key;
    set(second,{{"placement_references",replacement}});
    require(current(second).placement_references.front().id==row_id,"Replacing a support changed row identity");
    run(host,"undo");require(get(second).at("placement_references")==rows,"Reference replacement Undo lost identity");
    run(host,"redo");require(get(second).at("placement_references")==replacement,"Reference replacement Redo lost identity");
    set(second,{{"placement_references",rows}});
    set(second,{{"placement_references",Json::array({faces,faces})}});
    auto redundant=get(second).at("placement_references");
    require(redundant.at(0).at("id")!=redundant.at(1).at("id"),"Separate redundant rows share an identity");
    std::swap(redundant.at(0),redundant.at(1));set(second,{{"placement_references",redundant}});
    require(get(second).at("placement_references")==redundant,"Reordering duplicate supports changed their identities");
    rejected({{"placement_references",Json::array({redundant.at(0),redundant.at(0)})}},"invalid_arguments");
    auto unknown_row=rows;unknown_row.at(0)["id"]="missing-row";
    rejected({{"placement_references",unknown_row}},"invalid_arguments");
    set(second,{{"placement_references",rows}});
    auto broken=faces;broken["component"]["key"]="missing";rejected({{"placement_references",Json::array({broken})}},"missing_reference");
    broken=faces;broken["target"]["instance_path"]=path(second);rejected({{"placement_references",Json::array({broken})}},"invalid_reference");
    broken=faces;broken["component"]["instance_path"]=path(first);rejected({{"placement_references",Json::array({broken})}},"invalid_reference");
    broken=faces;broken["target"]["kind"]="axis";rejected({{"placement_references",Json::array({broken})}},"invalid_reference");
    broken=axis;broken["offset"]=1;rejected({{"placement_references",Json::array({broken})}},"invalid_arguments");
    broken=faces;broken["flip"]="true";rejected({{"placement_references",Json::array({broken})}},"invalid_arguments");
    rejected({{"placement_references",Json::array({faces,faces,faces,faces,faces})}},"invalid_arguments");
    rejected({{"placement_references",Json::array({faces,row("plane_coincident","origin:plane:xy",0)})}});
    for(const auto& values:{Json{{"x_mm",1000001}},Json{{"rotation_x_deg",181}},Json{{"x_mm","1"}},Json{{"unknown",0}},Json::object()})rejected({{"placement",values}});
    rejected({{"name","   "}});rejected({{"visible","yes"}});rejected(Json::object());
    rejected({{"instance_path",path(first)+path(second)},{"visible",false}},"unsupported_context");
    editing=true;rejected({{"visible",false}},"editing_in_progress");editing=false;
    set(second,{{"grounded",true}});rejected({{"placement",{{"x_mm",1}}}},"constrained_coordinate");set(second,{{"grounded",false}});
    // Proposed target cycle must be rejected even if one component is grounded.
    auto cycle=faces;cycle["component"]=ref(first,box,test::profile_key(live.open_part(source)->session.document(),box,"z_min"));cycle["target"]=ref(second,box,test::profile_key(live.open_part(source)->session.document(),box,"z_max"));
    rejected({{"instance_path",path(first)},{"placement_references",Json::array({cycle})}});
    const auto edit=workspace::prepare_component_edit(live,id,second);set(second,{{"name","Updated"}});
    bool stale=false;try{static_cast<void>(workspace::commit_component_properties(live,edit,edit.initial));}catch(const workspace::ComponentOperationError& e){stale=std::string(e.code)=="document_changed";}require(stale,"Stale Properties accepted");
    const auto bom_packet=current(second).calculated_source;
    const auto bom_placement=current(second).placement;
    set(second,{{"bom_ignore_variant",true}});
    require(current(second).bom_ignore_variant&&current(second).placement==bom_placement&&current(second).calculated_source.shares_with(bom_packet),
        "BOM option recalculated placement or geometry");
    run(host,"undo");require(!current(second).bom_ignore_variant,"BOM option did not undo");
    run(host,"redo");require(current(second).bom_ignore_variant,"BOM option did not redo");
    run(host,"save");const auto native=assembly::AssemblyDocument::load(dir/"properties.asmz");
    require(workspace::component_properties(*native.find_occurrence(second))==workspace::component_properties(current(second)),"Native file lost component properties");
    near(test::measured_volume(kernel,native.find_occurrence(second)->calculated_source.get()),6000);
    require(live.open_part(source)->session.revision()==source_revision,"Component properties edited the source Part");
    const auto mirror=run(host,"mirror.create",{{"source",second},{"local_plane","yz"}}).data.at("object").get<std::string>();
    set(mirror,{{"name","Own mirror"},{"visible",false}});
    rejected({{"instance_path",path(mirror)},{"grounded",false}},"read_only_copy");
    rejected({{"instance_path",path(mirror)},{"placement",{{"x_mm",5}}}},"read_only_copy");
    // Suppression is independent of relation evaluation until Regenerate.
    run(host,"document.relations.set",{{"relations","capacity = 1 / (6000 - round(model.volume))\n"}});
    const auto before_suppression=workspace::component_properties(current(second));
    set(second,{{"suppressed",true}});
    require(current(second).placement==before_suppression.placement&&
        current(second).placement_references==before_suppression.references&&current(second).placement_valid,
        "Suppression changed the authored placement or its validity");
    require(!host.execute({{"command","regenerate"}}).ok,"Invalid deferred relation was accepted");
    run(host,"undo");
    run(host,"document.relations.set",{{"relations",""}});
    const auto prepared=workspace::prepare_component_edit(live,id,second);
    const auto old_mirror=current(mirror).calculated_source;
    run(host,"activate",{{"document",source}});zima::test::resize_rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"container",box},{"length_mm","20"}});
    live.refresh_source_geometry();run(host,"activate",{{"document",id}});
    const auto fresh=current(second).calculated_source;near(test::measured_volume(kernel,fresh.get()),12000);
    auto renamed=prepared.initial;renamed.name="Current source retained";
    require(workspace::commit_component_properties(live,prepared,renamed),"Prepared name edit did not commit");
    require(current(second).calculated_source.shares_with(fresh)&&current(mirror).calculated_source.shares_with(old_mirror),
        "Prepared properties overwrote updated source geometry or regenerated a derived result");
    require(live.open_part(source)->session.is_dirty()&&zima::test::profile_dimension(document::PartDocument::load(dir/"source.prtz"),*document::PartDocument::load(dir/"source.prtz").find_container(box),0)==10,
        "Properties saved the authoritative source Part");
    // Followers precede their targets in component storage. Changing C must
    // settle B and then A without relying on tree/insertion order.
    run(host,"new",{{"type","assembly"},{"name","mate-chain"}});const auto chain_id=live.active_document_id();
    std::array<std::string,3> chain;
    for(auto& occurrence:chain)occurrence=run(host,"component.insert",{{"source",source}}).data.at("occurrence").get<std::string>();
    const auto chain_row=[&](std::size_t moving,std::size_t target,double distance){return Json{{"kind","plane_coincident"},
        {"component",ref(chain[moving],source+":origin","origin:plane:xy")},
        {"target",ref(chain[target],source+":origin","origin:plane:xy")},{"offset",distance}};};
    const auto chain_z=[&](std::size_t index){return live.open_assembly(chain_id)->session.document().find_occurrence(chain[index])->placement.z;};
    set(chain[0],{{"grounded",false},{"placement_references",Json::array({chain_row(0,1,2)})}});
    set(chain[1],{{"placement_references",Json::array({chain_row(1,2,3)})}});
    near(chain_z(1),3);near(chain_z(0),5);
    set(chain[2],{{"placement",{{"z_mm",10}}}});
    near(chain_z(2),10);near(chain_z(1),13);near(chain_z(0),15);
    run(host,"undo");near(chain_z(2),0);near(chain_z(1),3);near(chain_z(0),5);
    run(host,"redo");near(chain_z(0),15);
    run(host,"regenerate");near(chain_z(0),15);near(chain_z(1),13);near(chain_z(2),10);
    run(host,"save");
    const auto settled=assembly::AssemblyDocument::load(dir/"mate-chain.asmz");
    std::array<std::size_t,3> order{0,1,2};
    do {
        auto candidate=settled;
        for(std::size_t i=0;i<3;++i)candidate.components[i]=settled.components[order[i]];
        candidate.find_occurrence(chain[0])->placement.z=-40;
        candidate.find_occurrence(chain[1])->placement.z=70;
        // Several valid rows may depend on the same target occurrence.
        auto& rows=candidate.find_occurrence(chain[0])->placement_references;
        rows.push_back(rows.front());
        rows.back().id=kernel::make_stable_id();
        candidate.calculate_placement_references();
        near(candidate.find_occurrence(chain[0])->placement.z,15);
        near(candidate.find_occurrence(chain[1])->placement.z,13);
        near(candidate.find_occurrence(chain[2])->placement.z,10);
        for(std::size_t i=0;i<3;++i)require(candidate.components[i].occurrence_id==chain[order[i]]&&
            candidate.components[i].calculated_source.shares_with(settled.components[order[i]].calculated_source),
            "Mate solve reordered the tree or replaced source geometry");
        candidate.calculate_placement_references();near(candidate.find_occurrence(chain[0])->placement.z,15);
    }while(std::next_permutation(order.begin(),order.end()));
    auto cyclic=settled;
    auto back_edge=cyclic.find_occurrence(chain[0])->placement_references.front();
    back_edge.component_reference.instance_path=assembly::InstancePath{}.child(chain[2]);
    back_edge.target_reference.instance_path=assembly::InstancePath{}.child(chain[0]);
    back_edge.offset=0;
    cyclic.find_occurrence(chain[2])->placement_references={back_edge};
    const auto before_cycle=cyclic.components;
    bool cycle_failed=false;
    try{cyclic.calculate_placement_references();}catch(const std::runtime_error& e){
        cycle_failed=std::string(e.what()).find("cycle")!=std::string::npos;
    }
    require(cycle_failed,"Native mate evaluation accepted a cycle");
    for(std::size_t i=0;i<3;++i)require(cyclic.components[i].placement==before_cycle[i].placement&&
        cyclic.components[i].calculated_source.shares_with(before_cycle[i].calculated_source),
        "Rejected cyclic solve published a partial placement");
    // Native evaluation retains its existing grounded-component contract.
    cyclic.find_occurrence(chain[2])->grounded=true;
    cyclic.calculate_placement_references();near(cyclic.find_occurrence(chain[0])->placement.z,15);


}
}
int main(){try{const auto parent=fs::canonical(fs::temp_directory_path());const auto dir=parent/("zima-component-properties-"+document::PartDocument::create_default().document_id);
    require(fs::create_directory(dir),"Cannot create test directory");kernel::OcctKernel kernel;verify_authored_plane_chain(dir);verify(kernel,dir);require(dir.parent_path()==parent,"Unsafe cleanup");fs::remove_all(dir);
    std::cout<<"Component properties: original references, geometry, freedoms, locks, modes, native files, atomic failures and Undo passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
