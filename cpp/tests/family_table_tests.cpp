#include "profile_solid_fixture.hpp"
#include <zima/workspace/catalogue_copy.hpp>
#include <zima/workspace/component_copy.hpp>
#include <zima/workspace/local_component_copy.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/document/catalogue.hpp>
#include <zima/document/native_read_capture.hpp>
#include <fstream>
#include <zima/document/metadata.hpp>
#include "body_measurement_fixture.hpp"
#include <zima/workspace/drawing_sources.hpp>
#include <zima/drawing/balloon.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/feature_groups.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/bend.hpp>
#include <zima/kernel/mirror_geometry.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/panel_hem.hpp>
#include <zima/document/surface_thicken.hpp>
#include <zima/assembly/planar_motion.hpp>
#include <zima/assembly/component_positions.hpp>
#include <zima/workspace/component_properties.hpp>
#include <cstdlib>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/workspace/drawing_title_operations.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/command_host/host.hpp>
#include <cmath>
#include <iostream>
using namespace zima;
namespace fs=std::filesystem;
namespace {
void require(bool condition,const char* text){if(!condition)throw std::runtime_error(text);}
void catalogue_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    const auto list=document::catalogue_inputs("input(S, length)\nrequire(one_of(S,20,50,100))");
    require(list.size()==1&&list.front().choices==std::vector<double>{20,50,100},"Catalogue list missing");
    const auto range=document::catalogue_inputs("input(S, length)\nrequire(S >= 20 and S <= 500)\nrequire(on_step(S,1,20))");
    require(range.size()==1&&range[0].minimum==20&&range[0].maximum==500&&
        range[0].increment==1&&range[0].origin==20,"Catalogue range missing");
    {
        const auto bolt=fs::absolute("config/lib/02-ENGINEERING-TABLES/05-FASTENERS/04-SCREWS/01-HEX-HEAD/01-GRADE-AB/HHB-ISO4014-generated.prtz");
        const auto stamp=fs::last_write_time(bolt);
        document::CatalogueMetadata metadata;
        const auto base=document::read_catalogue_parameters(bolt,metadata);
        const auto family=document::parse_family_table(metadata.family_table);
        require(family.instances.size()==22&&base.flat.at("L")=="0","Unexpected bolt Family");
        const auto& row=family.instances.at(5);
        const auto inputs=document::catalogue_inputs(metadata.relations,row.values);
        require(row.name=="M16x080"&&inputs.size()==1&&inputs[0].default_dimension=="d12"&&
            inputs[0].choices==std::vector<double>{65,70,80,90,100,110,120,130,140,150,160},"Wrong M16 catalogue options");
        const auto make=[&](std::string value) {
            const auto temp=directory/("bolt-"+value);
            fs::create_directory(temp);
            const auto out=temp/"configured.prtz";
            workspace::stage_catalogue_copy({},kernel,bolt,{metadata.document_id,row.id,{{"L",value}}},out);
            return document::PartDocument::load(out);
        };
        bool gap=false;
        try{(void)make("75");}catch(const std::exception&){gap=true;}
        require(gap,"Non-catalogue M16 length accepted");
        const auto copy=make("130");
        require(copy.user_parameters.at("L")=="130"&&copy.user_parameters.at("stock")=="M16x130"&&
            copy.user_parameters.at("mass")=="0.243599"&&copy.user_parameters.at("standard")=="ISO 4014"&&
            copy.user_parameter_values.at("name")==base.values.at("name")&&copy.family.parent_id.empty()&&
            document::parse_family_table(copy.family_table).instances.empty()&&fs::last_write_time(bolt)==stamp,
            "Incorrect configured M16 copy or modified catalogue source");
        // Two evaluated rows share a catalogue file, but only equal rows
        // should be redirected. A detached row keeps its actual dimensions.
        const auto project=directory/"local-fasteners";fs::create_directory(project);
        auto owner=assembly::AssemblyDocument::create_default();
        const auto add=[&](const auto& member) {
            const auto id=metadata.document_id+":family:"+member.id;
            std::vector<kernel::BodyResult> bodies;
            const auto model=workspace::read_family_part(nullptr,bolt,id,bodies);
            owner.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
                member.name,id,bolt,bodies.back()));
        };
        for(unsigned n=0;n<10;++n)add(row);
        add(family.instances.at(6));
        const auto file=project/"fasteners.asmz";owner.save(file);
        workspace::Workspace live;
        live.part_write_error=[&](const fs::path& path)->std::string {
            return path==bolt?"The destination is read-only or protected.":"";
        };
        live.add_assembly(owner,file);live.activate(owner.document_id);
        const auto selected=assembly::InstancePath{}.child(owner.components.at(3).occurrence_id);
        const auto choice=workspace::local_copy_target(live,selected,directory);
        require(choice.has_value(),"Catalogue variant cannot be copied locally");
        const auto path=workspace::copy_and_relink_component(live,*choice,directory);
        const auto actual=document::PartDocument::load(path);
        const auto& edited=live.open_assembly(owner.document_id)->session.document();
        require(actual.family.parent_id.empty()&&actual.user_parameters.at("stock")=="M16x80"&&
            actual.user_parameters.at("standard")=="ISO 4014"&&path.parent_path()==project&&
            std::ranges::count(edited.components,actual.document_id,&assembly::PartOccurrence::source_document_id)==10&&
            edited.components.back().source_document_id==owner.components.back().source_document_id&&
            fs::last_write_time(bolt)==stamp,"Family copy lost length, changed catalogue or relinked another row");
        edited.save(file);
        workspace::Workspace cold;
        cold.part_write_error=live.part_write_error;
        const auto check=assembly::AssemblyDocument::load(file,workspace::native_source_resolver(cold));
        require(check.components.front().source_document_id==actual.document_id&&
            check.components.back().source_document_id==owner.components.back().source_document_id&&
            std::ranges::none_of(check.components,[](const auto& c){return c.source_missing;}),
            "Copied Family member did not survive reopen");
    }
    const auto root=fs::absolute("config/lib/02-ENGINEERING-TABLES/12-PIPES-VALVES/01-HEATING");
    for(bool elbow:{true,false}) {
        const auto source=root/(elbow?"02-ELBOWS/ELB-EN10253-1-3D-generated.prtz":
            "04-GASKETS/GSK-EN1514-1-IBC-PN16-generated.prtz");
        const auto base=directory/(elbow?"elbow":"gasket");
        fs::create_directory(base);
        const auto stamp=fs::last_write_time(source);
        document::CatalogueMetadata metadata;
        const auto params=document::read_catalogue_parameters(source,metadata);
        const auto table=document::parse_family_table(metadata.family_table);
        require(table.instances.size()==(elbow?27:19)&&metadata.units.at("Length")=="mm","Truncated catalogue");
        const auto hints=document::catalogue_inputs(metadata.relations);
        const std::string key=elbow?"TURN":"INSTALLED";
        require(hints.size()==1&&hints[0].name==key&&hints[0].angle==elbow,"Catalogue input missing");
        require(hints[0].minimum==0&&hints[0].minimum_exclusive&&
                (!elbow||(hints[0].maximum==180&&hints[0].maximum_exclusive)),"Strict catalogue limits missing");
        const auto& row=table.instances.at(2);
        const auto make=[&](const std::string& name,const std::string& value) {
            const auto temp=base/name;
            fs::create_directory(temp);
            const auto out=temp/"part.prtz";
            workspace::Workspace protectedSource;
            protectedSource.part_write_error=[root](const fs::path& path)->std::string{
                return path.string().starts_with(root.string())?"Protected":"";};
            workspace::stage_catalogue_copy(protectedSource,kernel,source,
                {metadata.document_id,row.id,{{key,value}}},out);
            return document::PartDocument::load(out);
        };
        bool rejected=false;
        try{(void)make("rejected",elbow?"180":"0");}
        catch(const std::exception&){rejected=true;}
        require(rejected,"Invalid dimension accepted");
        const auto part=make("project",elbow?"45":"3.5");
        require(part.document_id!=metadata.document_id&&part.family.parent_id.empty()&&
            document::parse_family_table(part.family_table).instances.empty(),"Standalone variant still linked");
        require(std::abs(std::stod(part.user_parameters.at(key))-(elbow?45.:3.5))<1e-8&&
                std::abs(std::stod(part.user_parameters.at("PIPE_OD"))-33.7)<1e-8,"Configured size missing");
        const auto full=base/"full";
        fs::create_directory(full);
        workspace::stage_catalogue_copy({},kernel,source,{metadata.document_id,{},{}},full/"original.prtz");
        require(document::parse_family_table(document::PartDocument::load(full/"original.prtz").family_table)==table,
            "Original lost Family rows");
        require(fs::last_write_time(source)==stamp&&document::read_native_user_parameters(source).flat==params.flat,
            "Original changed");
    }
}
void retired_fastener_test(const fs::path& directory) {
    const fs::path folder="config/lib/02-ENGINEERING-TABLES/05-FASTENERS/05-NUTS/01-HEXAGON/02-TYPE1-F";
    const auto scene=directory/"config/scenes/test.asmz";
    const auto generator=folder/"HN-ISO8673-generated.prtz";
    const auto file=directory/generator;
    const auto old=file.parent_path()/"HN-ISO8673-M08.0x1.00.prtz";
    fs::create_directories(file.parent_path());
    fs::create_directories(scene.parent_path());
    fs::copy_file("cpp/tests/fixtures/legacy-fastener.asmz",scene);
    const auto missing=[&]{
        workspace::Workspace w;
        const auto id=workspace::insert_native_document(w,workspace::read_native_document(scene));
        return w.open_assembly(id)->session.document().components.front().source_missing;
    };
    require(missing(),"A missing generator must not produce a Part");
    fs::copy_file(generator,file);
    workspace::Workspace w;
    document::NativeReadCapture reads;
    auto loaded=[&] {
        document::NativeReadCapture::Scope capture(reads);
        return workspace::read_native_document(scene,workspace::native_source_resolver(w));
    }();
    const auto id=workspace::insert_native_document(w,std::move(loaded));
    const auto& model=w.open_assembly(id)->session.document();
    require(model.components.size()==2&&reads.contains(file)&&reads.unchanged(),"Factory source was not tracked");
    const auto& part=model.components.back();
    require(!part.source_missing&&part.placement_valid&&model.remaining_degrees_of_freedom(part.occurrence_id)==1&&
        part.source_path==old&&part.source_document_id=="01a150e5b67a7d44a7d41843817f809b"&&part.density_kg_mm3&&
        std::abs(*part.density_kg_mm3*part.mass_volume_mm3-.005716657538403934)<1.e-9,"Legacy nut lost its identity, mates or mass");
    auto probe=part;
    auto resolve=workspace::native_source_resolver(w);
    probe.source_document_id.back()='0';
    require(!resolve(probe),"Matched legacy source by path alone");
    probe=part;
    probe.source_path=directory/old.filename();
    require(!resolve(probe),"Matched an unrelated project path by legacy ID");
    const auto round=scene.parent_path()/"round.asmz";
    model.save(round);
    const auto rows=workspace::build_bom_rows_for_source(id,round,nullptr);
    require(rows.size()==1&&rows[0].quantity==2&&rows[0].parameters.at("stock")=="M8x1"&&
            rows[0].parameters.at("standard")=="ISO 8673","Missing historical BOM data");
    const auto opened=workspace::open_component_source(w,id,assembly::InstancePath{}.child(part.occurrence_id));
    require(opened.path==old&&w.open_part(opened.document_id)&&!fs::exists(old),"Activation rewrote the library");
    { std::ofstream changed(file,std::ios::binary|std::ios::app);changed.put(' '); }
    require(!reads.unchanged()&&missing(),"Used stale recovery after generator changes");
    fs::copy_file(generator,file,fs::copy_options::overwrite_existing);
    fs::copy_file(file,old);
    probe=w.open_assembly(id)->session.document().components.back();
    require(!resolve(probe),"Masked an existing source with a generated variant");
}
void fastener_family_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    constexpr auto file="SHCS-ISO4762-generated.prtz";
    const auto path=directory/file;
    fs::copy_file(fs::path("examples/fasteners")/file,path);
    workspace::Workspace live;
    const auto generic=workspace::insert_native_document(live,workspace::read_native_document(path));
    const auto& original=live.open_part(generic)->session;
    const auto revision=original.revision();
    const auto table=workspace::family_table(live,generic);
    const auto& size=table.bindings.at("d62");
    const auto cylinder=original.document().find_container(size.owner_id)->shaft_thread.cylinder;
    auto bad=table;
    bad.instances.front().values["d62"]="8.123";
    const auto reject=[&] {
        try{static_cast<void>(workspace::set_family_table(live,generic,bad));}
        catch(const std::invalid_argument&){return original.revision()==revision;}
        return false;
    };
    require(reject(),"Unsupported nominal size accepted");
    bad=table;
    bad.columns.push_back("d63");
    bad.bindings["d63"]={"dimension",size.owner_id,"parameter:root_diameter"};
    for(auto& row:bad.instances)row.values["d63"]="6.466";
    require(reject(),"A root diameter override can undo catalogue selection");
    for(int mode=0;mode<3;++mode) {
        auto draft=original.document();
        auto& f=*draft.find_container(size.owner_id);
        if(mode==0)f.value_locks.insert("pitch");
        if(mode==1)f.shaft_thread.root_diameter+=.01;
        if(mode==2){f.shaft_thread.pitch=1;f.shaft_thread.designation="M8x1";}
        workspace::Workspace other;
        other.add_part(std::move(draft));
        const auto refs=workspace::family_references(other,generic);
        require(std::ranges::none_of(refs,[&](const auto& r){return r.binding==size;}),
            "Locked, fine or custom thread offered as a coarse size");
    }

    std::map<std::string,std::string> ids;
    // Reference volumes from the separate M8x35 and M10x40 factory models.
    for(const auto& row:table.instances) {
        const auto id=workspace::open_family_instance(live,kernel,generic,row.name,false);
        ids[row.name]=id;
        const auto& session=live.open_part(id)->session;
        const auto& part=session.document();
        const auto& body=session.calculated_boundaries().back();
        const bool m8=row.name.starts_with("M8x");
        const auto length=std::stod(row.name.substr(row.name.find('x')+1));
        const double diameter=m8?8:10,pitch=m8?1.25:1.5;
        const auto& thread=part.find_container(size.owner_id)->shaft_thread;
        require(thread.designation==(m8?"M8":"M10")&&thread.nominal_diameter==diameter&&thread.pitch==pitch&&
            thread.root_diameter==(m8?6.466:8.16)&&thread.length==length-5*pitch,"Wrong external thread or runout");
        const auto expected=(m8?2685.32706630487:4852.17194012943)+
            (length-(m8?35:40))*std::acos(-1.)*diameter*diameter/4;
        require(body.calculation_errors.empty()&&body.physical_properties_current&&
            std::abs(test::measured_volume(kernel,body)-expected)<1.e-6,"Wrong socket or shaft geometry");
        require(part.user_parameters.at("stock")==row.name&&
            std::abs(std::stod(part.user_parameters.at("mass"))-expected*7.85e-6)<5.01e-7,"Stale Family stock or mass");
    }
    const auto& saved=live.open_part(generic)->session;
    saved.document().save(path,saved.calculated_boundaries());
    for(const auto& [name,id]:ids) {
        std::vector<kernel::BodyResult> bodies;
        const auto part=workspace::read_family_part(nullptr,path,id,bodies);
        require(part.family.parent_id==generic&&part.user_parameters.at("stock")==name&&
            !bodies.empty()&&bodies.back().calculation_errors.empty(),"Saved screw member lost its state");
    }

    const auto small=ids.at("M8x35"),large=ids.at("M10x40");
    auto base=assembly::AssemblyDocument::create_default();
    const auto owner=base.document_id;
    const auto file_name=directory/"screws.asmz";
    live.add_assembly(base,file_name);
    live.display_top_level(owner);live.activate(owner);
    const auto bolt=workspace::insert_component(live,owner,small);
    const auto second=workspace::insert_component(live,owner,small);
    auto& session=live.open_assembly(owner)->session;
    auto placed=session.document();
    placed.find_occurrence(second)->placement.x=40;
    const auto axis=assembly::MateReferenceKind::Axis,plane=assembly::MateReferenceKind::Face;
    auto& mates=placed.find_occurrence(bolt)->placement_references;
    mates.push_back({assembly::MateKind::AxisCoincident,
        {assembly::MateReferenceKind::CylinderFace,assembly::InstancePath{}.child(bolt),cylinder.owner_id,cylinder.semantic_key},
        {axis,{},owner+":origin","origin:axis:z"},0,true});
    mates.push_back({assembly::MateKind::PlaneCoincident,
        {plane,assembly::InstancePath{}.child(bolt),small+":origin","origin:plane:xy"},
        {plane,{},owner+":origin","origin:plane:xy"}});
    placed.calculate_placement_references();
    require(placed.find_occurrence(bolt)->placement_valid,"Initial screw placement failed");
    session.commit(placed);
    require(workspace::replace_component(live,kernel,owner,bolt,large),"Screw replacement failed");
    const auto& changed=live.open_assembly(owner)->session.document();
    const auto* screw=changed.find_occurrence(bolt);
    require(screw->placement_valid&&screw->placement_references.size()==2&&
        changed.resolve_axis(screw->placement_references.front().component_reference).status==assembly::MateStatus::Valid&&
        changed.resolve_plane(screw->placement_references.back().component_reference).status==assembly::MateStatus::Valid&&
        screw->placement==placed.find_occurrence(bolt)->placement&&changed.find_occurrence(second)->source_document_id==small,
        "Changing screw size damaged a mate or another occurrence");
    std::set<std::string> stock;
    for(const auto& r:workspace::build_bom_rows_for_source(owner,file_name,&live))stock.insert(r.parameters.at("stock"));
    require(stock==std::set<std::string>{"M8x35","M10x40"},"Wrong screw BOM");
    for(const auto direction:{workspace::HistoryDirection::Undo,workspace::HistoryDirection::Redo})
        require(workspace::step_document_history(live,owner,direction)&&
            live.open_assembly(owner)->session.document().find_occurrence(bolt)->source_document_id==
                (direction==workspace::HistoryDirection::Undo?small:large),"Screw replacement history failed");
}

void position_family_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    auto part=document::PartDocument::create_default();
    part.history={test::rectangular_feature(part,{10,4,2})};
    auto calculated=kernel.evaluate_history(part.kernel_operations());
    const auto path=directory/"slide.prtz",file=directory/"slides.asmz";part.save(path,calculated);
    auto base=assembly::AssemblyDocument::create_default();base.name="Slides";
    for(int i=0;i<2;++i)base.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "Slide",part.document_id,path,calculated.back()));
    const auto generic=base.document_id,left=base.components[0].occurrence_id,right=base.components[1].occurrence_id;
    const auto face=assembly::MateReferenceKind::Face;
    auto& a=base.components[0];auto& b=base.components[1];
    a.placement_references.push_back({assembly::MateKind::PlaneCoincident,
        {face,assembly::InstancePath{}.child(left),part.document_id+":origin","origin:plane:xy"},
        {face,{},generic+":origin","origin:plane:xy"}});
    a.placement_references.front().upper_limit=50;
    b.placement.x=10;
    base.synchronize_history();base.calculate_placement_references();
    auto moved=a;moved.placement_references.front().offset=25;
    const auto travel=assembly::capture_position(moved,"Extended"); // stale Z seed must be solved
    const auto rest=assembly::capture_position(a,"Home");
    b.positions.push_back(assembly::capture_position(b,"Home"));
    auto other=b;other.placement.x=35;other.placement.rotation_z=30;
    const auto turned=assembly::capture_position(other,"Extended");
    b.positions.push_back(turned);
    workspace::Workspace live;live.add_assembly(base,file);
    const auto doc=[&](const std::string& id)->const auto&{return live.open_assembly(id)->session.document();};
    auto edit=workspace::prepare_component_edit(live,generic,left);
    auto draft=edit.initial;draft.positions={rest,travel};
    const auto calls=kernel::body_calculation_count.load();
    require(workspace::commit_component_properties(live,edit,draft),"Position save failed");
    edit=workspace::prepare_component_edit(live,generic,left);
    require(!workspace::commit_component_properties(live,edit,edit.initial)&&
        live.open_assembly(generic)->session.revision()==edit.revision&&kernel::body_calculation_count.load()==calls,
        "Unchanged position generated geometry or history");
    auto expect_error=[](const auto& action) {
        try{action();}catch(const std::exception&){return;}
        throw std::runtime_error("Invalid position accepted");
    };
    const auto packet=doc(generic).serialized();
    expect_error([&]{
        auto bad=packet;bad["format_version"]=62;bad.erase("sketch_truss");bad.erase("welds");
        static_cast<void>(assembly::AssemblyDocument::from_serialized(bad));
    });
    expect_error([&]{
        auto bad=packet;auto& items=bad["components"][0]["positions"];items[1]["id"]=items[0]["id"];
        static_cast<void>(assembly::AssemblyDocument::from_serialized(bad));
    });
    {
        auto old=packet;
        old["format_version"]=63;old.erase("sketch_truss");old.erase("welds");
        for(auto& c:old["components"]) {
            c.erase("active_position_id");
            for(auto& position:c["positions"]) {
                for(const auto& r:position["references"])
                    position["mates"][r["id"].get<std::string>()]={{"kind",r["mate_type"]},{"offset",r["offset"]},{"flip",r["flip"]}};
                position.erase("references");
            }
        }
        const auto restored=assembly::AssemblyDocument::from_serialized(old);
        require(restored.components[0].positions==draft.positions,"Legacy position lost its original planes");
    }
    auto locked=doc(generic).components[0];locked.placement_references.front().offset_locked=true;
    expect_error([&]{assembly::recall_position(locked,travel.id);});
    locked.placement_references.front().offset_locked=false;locked.placement_references.front().upper_limit=20;
    expect_error([&]{assembly::recall_position(locked,travel.id);});
    require(locked.placement_references.front().offset==0,"Failed recall modified a mate");
    locked.placement_references.clear();
    auto free_position=assembly::capture_position(locked,"Free");
    locked.positions.push_back(free_position);
    assembly::recall_position(locked,travel.id);
    require(locked.placement_references==moved.placement_references&&locked.active_position_id==travel.id,
        "Independent position did not restore original supports");
    assembly::recall_position(locked,free_position.id);
    require(locked.placement_references.empty(),"Free position retained another position's mates");
    {
        auto independent=doc(generic);
        auto& c=independent.components.front();
        auto yz=rest;yz.name="Side";yz.id=kernel::make_stable_id();
        auto& r=yz.references.front();
        r.component_reference.semantic_key=r.target_reference.semantic_key="origin:plane:yz";
        r.offset=15;
        c.positions.push_back(yz);
        assembly::recall_position(c,yz.id);
        independent.calculate_placement_references();
        require(c.placement_valid&&std::abs(std::abs(c.placement.x)-15)<1e-8,"Independent YZ planes not solved");
        auto reload=assembly::AssemblyDocument::from_serialized(independent.serialized());
        auto& copy=reload.components.front();
        require(copy.active_position_id==yz.id&&copy.placement_references==yz.references,"Position ID or YZ planes lost");
        assembly::recall_position(copy,travel.id);
        require(copy.placement_references==travel.references&&copy.positions.back()==yz,"XY recall changed YZ planes");
    }
    document::FamilyTable table;table.columns={"Left","Right","Visible"};
    table.bindings["Left"]={"position",left,"position"};table.bindings["Right"]={"position",right,"position"};
    table.bindings["Visible"]={"component",right,{}};
    table.instances={{"Work",{{"Left",travel.id},{"Right",turned.id},{"Visible","yes"}}},
                     {"Service",{{"Left",rest.id},{"Visible","no"}}}};
    auto wrong=table;wrong.instances.front().values["Right"]=travel.id;
    expect_error([&]{static_cast<void>(workspace::set_family_table(live,generic,wrong));});
    require(workspace::set_family_table(live,generic,table),"Position table unchanged");
    edit=workspace::prepare_component_edit(live,generic,left);draft=edit.initial;draft.positions.pop_back();
    expect_error([&]{static_cast<void>(workspace::commit_component_properties(live,edit,draft));});
    const auto work=workspace::open_family_instance(live,kernel,generic,"Work");
    const auto service=workspace::open_family_instance(live,kernel,generic,"Service");
    const auto check=[&](const assembly::AssemblyDocument& row) {
        const auto& c=*row.find_occurrence(left);
        require(c.placement_valid&&std::abs(std::abs(c.placement.z)-25)<1e-8&&
                c.placement_references.front().offset==25&&c.placement_references.front().id==a.placement_references.front().id,
                "Variant did not solve the original mate");
        require(row.find_occurrence(right)->placement==turned.placement&&!row.find_occurrence(right)->suppressed,
                "Variant did not restore free coordinates");
    };
    check(doc(work));
    require(doc(service).find_occurrence(right)->suppressed&&doc(service).find_occurrence(right)->placement==b.placement&&
            doc(service).find_occurrence(left)->placement==a.placement,"Presence or inherited position leaked between variants");
    edit=workspace::prepare_component_edit(live,generic,left);draft=edit.initial;draft.positions.back().name="Working stroke";
    require(workspace::commit_component_properties(live,edit,draft),"Position rename failed");check(doc(work));
    require(workspace::step_document_history(live,generic,workspace::HistoryDirection::Undo)&&
        doc(generic).components[0].positions.back()==travel,"Position undo failed");
    require(workspace::step_document_history(live,generic,workspace::HistoryDirection::Redo)&&
        doc(work).components[0].positions.back().name=="Working stroke","Position redo failed");
    auto changed=workspace::family_table(live,generic);
    changed.instances.front().values.erase("Left");
    require(workspace::set_family_table(live,generic,changed)&&doc(work).components[0].placement==a.placement,
        "An empty cell did not restore the construction position");
    changed.instances.front().values["Left"]=travel.id;
    require(workspace::set_family_table(live,generic,changed),"Re-selecting the named position did not update the row");
    check(doc(work));
    auto shared=doc(work);shared.components[1].name="Shared name";live.open_assembly(work)->session.commit(shared);
    require(doc(generic).components[0].placement==a.placement&&doc(generic).components[1].placement==b.placement,
        "Editing the variant moved the generic");
    check(doc(work));
    const auto saved=workspace::prepare_document_save(live,generic,file).write();
    require(workspace::complete_document_save(live,saved),"Position family save failed");
    const auto reopened=workspace::read_family_assembly(nullptr,file,work);
    check(reopened);
    auto expected=draft.positions;
    for(auto& position:expected)for(auto& r:position.references)
        if(r.target_reference.owner_id==generic+":origin")r.target_reference.owner_id=work+":origin";
    require(reopened.components[0].positions==expected&&reopened.components[0].active_position_id==travel.id,
        "Native position packet or variant-local support changed");
    auto sheet=drawing::DrawingDocument::create_default();sheet.source_document_id=generic;sheet.source_path=file;
    workspace::select_family_drawing_source(sheet,live,sheet.sheets.front().id,work);
    require(sheet.sheets.front().selected_source_document_id==work,"Cannot select positioned Assembly in Drawing");
}
void mechanism_family_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    auto part=document::PartDocument::create_default();
    part.history={test::rectangular_feature(part,{10,4,2})};
    auto calculated=kernel.evaluate_history(part.kernel_operations());
    const auto part_file=directory/"mechanism-member.prtz";part.save(part_file,calculated);
    auto base=assembly::AssemblyDocument::create_default();base.name="Mechanism family";
    for(const auto* name:{"Base","Arm"})base.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        name,part.document_id,part_file,calculated.back()));
    const auto fixed=base.components[0].occurrence_id,moving=base.components[1].occurrence_id;
    const auto definition=[&](const std::string& owner,const char* name) {
        assembly::PlanarMechanismDefinition m;m.name=name;
        m.plane_reference=assembly::MateReference{assembly::MateReferenceKind::Face,{},owner+":origin","origin:plane:xy"};
        m.components={{fixed,true,false},{moving,false,false}};
        assembly::MechanismJoint j;j.name="Pivot";
        j.references=assembly::MechanismReferencePair{
            {assembly::MateReferenceKind::Point,assembly::InstancePath{}.child(fixed),part.document_id+":origin","origin:point"},
            {assembly::MateReferenceKind::Point,assembly::InstancePath{}.child(moving),part.document_id+":origin","origin:point"}};
        m.joints={j};m.driven_joint_id=j.id;return m;
    };
    base.mechanisms={definition(base.document_id,"Generic pivot")};base.synchronize_history();
    const auto flexible_definition=[&](assembly::PlanarMechanismDefinition m) {
        m.id=kernel::make_stable_id();m.name+=" flexible input";m.kinematics=assembly::MechanismKinematics::Spatial;m.plane_reference.reset();
        for(auto* r:{&m.joints[0].references->first,&m.joints[0].references->second}) {
            r->kind=assembly::MateReferenceKind::Axis;r->semantic_key="origin:axis:z";
        }
        // An unavailable Part input is retained for repair independently in
        // each variant; resolving real geometry is covered by the native
        // flexible-motion matrix, not fabricated by this ownership fixture.
        m.flexibility.push_back({moving,"unavailable-definition","retained-input",m.joints[0].id,-2});return m;
    };
    base.mechanisms.push_back(flexible_definition(base.mechanisms.front()));
    const auto generic=base.document_id;const auto file=directory/"mechanism-family.asmz";
    workspace::Workspace live;live.add_assembly(base,file);
    document::FamilyTable table;table.columns={"Arm"};table.bindings["Arm"]={"component",moving,{}};
    table.instances={{"Complete",{{"Arm","yes"}}},{"Alternate",{{"Arm","yes"}}}};
    static_cast<void>(workspace::set_family_table(live,generic,table));
    const auto first=workspace::open_family_instance(live,kernel,generic,"Complete");
    const auto second=workspace::open_family_instance(live,kernel,generic,"Alternate");
    require(live.open_assembly(first)->session.document().mechanisms.empty()&&
        live.open_assembly(second)->session.document().mechanisms.empty(),"New Family variants inherited the generic mechanism");
    auto draft=live.open_assembly(first)->session.document();draft.mechanisms={definition(first,"First pivot")};
    draft.mechanisms.push_back(flexible_definition(draft.mechanisms.front()));const auto first_definitions=draft.mechanisms;
    const auto first_mechanism=draft.mechanisms.front();live.open_assembly(first)->session.commit(draft);
    draft=live.open_assembly(second)->session.document();draft.mechanisms={definition(second,"Second pivot")};
    draft.mechanisms.push_back(flexible_definition(draft.mechanisms.front()));draft.mechanisms.back().flexibility[0].ratio=3;
    const auto second_definitions=draft.mechanisms;
    const auto second_mechanism=draft.mechanisms.front();live.open_assembly(second)->session.commit(draft);
    const auto isolated=[&] {
        require(live.open_assembly(generic)->session.document().mechanisms==base.mechanisms&&
            live.open_assembly(first)->session.document().mechanisms==first_definitions&&
            live.open_assembly(second)->session.document().mechanisms==second_definitions,
            "Family mechanism edits escaped their owning variant");
    };isolated();
    assembly::PreparedPlanarMotion motion(live.open_assembly(first)->session,first_mechanism.id);
    require(motion.move_to(live.open_assembly(first)->session,.25).valid(),"Family motion could not move its present arm");
    const auto construction=live.open_assembly(first)->session.document().find_occurrence(moving)->placement;
    auto rows=workspace::family_table(live,generic);rows.instances[0].values["Arm"]="no";
    static_cast<void>(workspace::set_family_table(live,generic,rows));isolated();
    require(!motion.source_current(live.open_assembly(first)->session),"Suppression retained a prepared Family motion");
    bool missing=false;
    try {assembly::PreparedPlanarMotion unavailable(live.open_assembly(first)->session,first_mechanism.id);}
    catch(const assembly::MotionPreparationError& e){missing=e.issue==assembly::MotionPreparationIssue::MissingComponent&&e.identity==moving;}
    require(missing&&live.open_assembly(first)->session.document().find_occurrence(moving)->placement==construction,
        "Missing Family member moved or rebound a mechanism link");
    require(workspace::step_document_history(live,first,workspace::HistoryDirection::Undo),"Family suppression Undo failed");
    isolated();assembly::PreparedPlanarMotion restored(live.open_assembly(first)->session,first_mechanism.id);
    require(restored.move_to(live.open_assembly(first)->session,-.2).valid(),"Family Undo did not restore motion availability");
    require(workspace::step_document_history(live,first,workspace::HistoryDirection::Redo),"Family suppression Redo failed");isolated();
    // Closed siblings must retain their private mechanism when shared geometry
    // or another member is edited. Its packet remains in the single native file.
    require(live.remove(second),"Cannot close Family sibling fixture");
    draft=live.open_assembly(first)->session.document();draft.components[0].name="Shared base rename";
    live.open_assembly(first)->session.commit(draft);
    require(workspace::open_family_instance(live,kernel,generic,"Alternate")==second,"Family row identity changed");isolated();
    const auto saved=workspace::prepare_document_save(live,first,file).write();
    require(workspace::complete_document_save(live,saved),"Family mechanism save failed");
    const auto reopened=workspace::read_family_assembly(nullptr,file,first);
    const auto sibling=workspace::read_family_assembly(nullptr,file,second);
    require(reopened.mechanisms==first_definitions&&sibling.mechanisms==second_definitions&&
        reopened.find_occurrence(moving)->suppressed&&reopened.find_occurrence(moving)->placement==construction&&
        assembly::AssemblyDocument::load(file).mechanisms==base.mechanisms,
        "Native Family reopen lost mechanism ownership or unavailable-link state");
    rows=workspace::family_table(live,generic);rows.instances[0].values["Arm"]="yes";
    static_cast<void>(workspace::set_family_table(live,generic,rows));isolated();
    assembly::PreparedPlanarMotion repaired(live.open_assembly(first)->session,first_mechanism.id);
    require(repaired.move_to(live.open_assembly(first)->session,.3).valid(),"Returning the Family member did not repair motion");
    std::cout<<"Family mechanisms: isolated generic/member definitions, closed sibling, suppression/invalidation, last frame, Undo/Redo, native reopen and restoration passed\n";
}
double volume(const kernel::OcctKernel& engine,const workspace::Workspace& live,const std::string& id){return test::measured_volume(engine,live.open_part(id)->session.calculated_boundaries().back());}
void mirror_family_test(const kernel::OcctKernel& engine,const fs::path& directory) {
    auto base=document::PartDocument::create_default();
    std::vector<kernel::BodyResult> cache;
    std::string source,mirror;
    if(const auto* path=std::getenv("ZIMA_VERIFY_MIRROR_FAMILY_MODEL")) {
        base=document::PartDocument::load(fs::u8path(path),&cache);
        for(const auto& body:base.body_history.bodies())if(body.derived_copy&&!body.derived_copy->pattern) {
            mirror=body.scope.id;source=body.derived_copy->source_ids.front();break;
        }
    } else {
        auto block=test::rectangular_feature(base,{10,8,6});block.placement.y=20;
        auto cut=test::rectangular_feature(base,{2,2,6});cut.placement.x=4;cut.placement.y=23;
        cut.combine_mode=document::CombineMode::Subtract;
        base.history={block,cut};document::BodyHistoryGraph graph;
        source=graph.create_body("Source");graph.insert({document::PartHistoryKind::Feature,block.id});
        graph.insert({document::PartHistoryKind::Feature,cut.id});graph.activate({});
        document::BodyHistory copy;copy.name="Mirror";copy.scope.id="family-mirror";
        copy.derived_copy=document::DerivedCopyParameters{{source},{{},"family-mirror:origin","origin:plane:xz"}};
        copy.derived_copy->resolved_plane={{0,0,0},{0,1,0}};
        mirror=graph.create_derived_copy(copy);base.set_body_history(graph);
        cache=workspace::calculate_part_with_resolved_references(engine,base,nullptr,{true});
    }
    require(!source.empty()&&!mirror.empty()&&!cache.empty(),"Mirror Family fixture is incomplete");
    const auto plane=base.body_history.find(mirror)->derived_copy->resolved_plane;
    const auto original=cache.back().body_outputs.at(source).get();
    if(!std::getenv("ZIMA_VERIFY_MIRROR_FAMILY_MODEL")) {
        // Scoped exact-reference packets are sparse, not cumulative. Their
        // live coverage proof must disappear on load without changing geometry.
        auto sparse=cache;
        sparse.front().mesh.original_references.points.push_back(
            {{1,2,3},{base.history.front().id,"vertex:reference-test",{}}});
        const auto& ref=sparse.front().mesh.original_references.points.front().reference;
        sparse.front().history_reference_coverage.insert({ref.owner_id,ref.semantic_key,{}});
        std::vector<kernel::BodyResult> restored;
        auto copy=document::PartDocument::from_serialized(base.serialized(sparse),&restored);
        require(restored.front().history_reference_coverage.empty(),"Native load retained ephemeral calculation proof");
        for(int cycle=0;cycle<3;++cycle) {
            copy=document::PartDocument::from_serialized(copy.serialized(restored),&restored);
            for(std::size_t i=0;i<sparse.size();++i)
                require(document::serialize_viewer_reference_geometry(sparse[i].mesh.original_references)==
                        document::serialize_viewer_reference_geometry(restored.at(i).mesh.original_references),
                    "Repeated native Save changed a sparse history reference packet");
        }
    }
    const double expected_volume=test::measured_volume(engine,original);
    const auto generic=base.document_id;
    workspace::Workspace live;live.add_part(base,cache,directory/"mirror-family.prtz");live.activate(generic);
    document::FamilyTable table;table.columns={"Source","Mirror"};
    table.bindings={{"Source",{"body",source,{}}},{"Mirror",{"body",mirror,{}}}};
    table.instances={{"Original",{{"Source","yes"},{"Mirror","no"}}},{"Mirrored",{{"Source","no"},{"Mirror","yes"}}}};
    static_cast<void>(workspace::set_family_table(live,generic,table));
    std::vector<std::string> variants;
    for(const bool mirrored:{false,true}) {
        const auto id=workspace::open_family_instance(live,engine,generic,mirrored?"Mirrored":"Original");variants.push_back(id);
        auto* part=live.open_part(id);const auto& model=part->session.document();
        require(model.body_history.find(source)->suppressed==mirrored&&model.body_history.find(mirror)->suppressed!=mirrored,
            "Family did not preserve independent source/Mirror presence");
        require(model.body_history.visible_context()==std::vector<std::string>{mirrored?mirror:source},
            "Family View contains the suppressed Body");
        require(std::abs(volume(engine,live,id)-expected_volume)<1e-6,"Family mass geometry includes both Bodies");
        const auto& mesh=part->session.calculated_boundaries().back().mesh;
        const auto expected=mirrored?kernel::mirrored_viewer_mesh(original.mesh,plane,mirror):original.mesh;
        const auto bounds=[](const kernel::ViewerMesh& value) {
            std::array<double,6> result{1e100,1e100,1e100,-1e100,-1e100,-1e100};
            for(const auto& p:value.vertices) {
                const std::array<double,3> v{p.x,p.y,p.z};
                for(int axis=0;axis<3;++axis){result[axis]=std::min(result[axis],v[axis]);result[axis+3]=std::max(result[axis+3],v[axis]);}
            }return result;
        };
        const auto actual_bounds=bounds(mesh),expected_bounds=bounds(expected);
        for(int i=0;i<6;++i)if(std::abs(actual_bounds[i]-expected_bounds[i])>=1e-6) {
            std::cerr<<"Mirror="<<mirrored<<" bound="<<i<<" actual="<<actual_bounds[i]<<" expected="<<expected_bounds[i]<<'\n';
            throw std::runtime_error("Family contains the wrong handed geometry");
        }
        auto regenerated=model;auto regenerated_cache=workspace::calculate_part_with_resolved_references(engine,regenerated,nullptr,{true});
        require(std::abs(test::measured_volume(engine,regenerated_cache.back())-expected_volume)<1e-6,
            "Cold Family regeneration lost the suppressed Mirror source");
        std::vector<kernel::BodyResult> roundtrip_cache;
        auto roundtrip=document::PartDocument::from_serialized(regenerated.serialized(regenerated_cache),&roundtrip_cache);
        for(std::size_t i=0;i<regenerated_cache.size();++i)
            require(document::serialize_viewer_reference_geometry(roundtrip_cache.at(i).mesh.original_references)==
                    document::serialize_viewer_reference_geometry(regenerated_cache[i].mesh.original_references),
                "Family native roundtrip changed exact reference geometry");
        static_cast<void>(document::PartDocument::from_serialized(roundtrip.serialized(roundtrip_cache)));
        static_cast<void>(workspace::regenerate_part(live,engine,id));
        try {
            const auto saved=workspace::prepare_document_save(live,id,directory/"mirror-family.prtz").write();
            require(workspace::complete_document_save(live,saved),"Family Save was not published");
        } catch(const std::exception&) {
            const auto& cache=live.open_part(generic)->session.calculated_boundaries();
            for(std::size_t i=0;i<cache.size();++i) {
                const auto& refs=cache[i].mesh.original_references;
                std::cerr<<"Generic boundary "<<i<<": vertices="<<refs.vertices.size()<<" triangles="<<refs.triangles.size()<<" edges="<<refs.edges.size()<<" points="<<refs.points.size()<<" axes="<<refs.axes.size()<<'\n';
            }
            for(const auto& [name,packet]:live.open_part(generic)->session.document().family.evaluated) {
                std::vector<kernel::BodyResult> member_cache;
                static_cast<void>(document::PartDocument::from_serialized(*packet,&member_cache));
                for(std::size_t i=0;i<member_cache.size();++i) {
                    const auto& refs=member_cache[i].mesh.original_references;
                    std::cerr<<"Member "<<name<<" boundary "<<i<<": vertices="<<refs.vertices.size()<<" triangles="<<refs.triangles.size()<<" edges="<<refs.edges.size()<<" points="<<refs.points.size()<<" axes="<<refs.axes.size()<<" exact="<<member_cache[i].history_reference_coverage.size()<<'\n';
                }
            }
            throw;
        }
    }
    const auto saved=directory/"mirror-family.prtz";
    live.open_part(generic)->session.document().save(saved,live.open_part(generic)->session.calculated_boundaries());
    for(const auto& id:variants) {
        std::vector<kernel::BodyResult> reopened;
        const auto model=workspace::read_family_part(nullptr,saved,id,reopened);
        require(model.family.parent_id==generic&&!reopened.empty()&&std::abs(test::measured_volume(engine,reopened.back())-expected_volume)<1e-6,
            "Saved Family variant lost its calculated Body");
    }
    auto assembly=assembly::AssemblyDocument::create_default();const auto assembly_id=assembly.document_id;live.add_assembly(assembly);
    for(const auto& id:variants) {
        const auto occurrence=live.insert_open_part(assembly_id,id,id);
        require(std::abs(test::measured_volume(engine,live.open_assembly(assembly_id)->session.document().find_occurrence(occurrence)->calculated_source.get())-expected_volume)<1e-6,
            "Assembly inserted both generic Bodies instead of one Family variant");
    }
    require(workspace::step_document_history(live,generic,workspace::HistoryDirection::Undo),"Mirror Family Undo failed");
    require(workspace::step_document_history(live,generic,workspace::HistoryDirection::Redo),"Mirror Family Redo failed");
    std::cout<<"Mirror Family: opposite presence, handed bounds, volume, cold regeneration, native reopen, Assembly insertion and Undo/Redo passed\n";
}
void fractional_family_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    auto base=document::PartDocument::create_default();base.name="Fractional base";
    auto box=test::rectangular_feature(base,{10.5,8,6});base.history={box};
    const auto [owner,key]=test::family_length_binding(base,box);
    auto& annotated=*std::ranges::find(std::ranges::find(base.sketches,owner,&sketcher::Sketch::id)->dimensions,key.substr(10),&sketcher::SketchDimension::id);
    annotated.tolerance_mode="deviations";annotated.upper_tolerance="0.0254";annotated.lower_tolerance="0.0127";annotated.annotation_decimals=4;
    base.synchronize_dimension_identifiers();
    document::FamilyTable table;table.columns={"Length"};table.bindings["Length"]={"dimension",owner,key};
    table.instances={{"Fractional member",{{"Length","20.25"}}}};
    workspace::Workspace live;const auto id=base.document_id;
    live.add_part(base,kernel.evaluate_history(base.kernel_operations()),directory/"fractional.prtz");
    static_cast<void>(workspace::set_family_table(live,id,table));
    const auto variant=workspace::open_family_instance(live,kernel,id,"Fractional member");
    const auto native_length=[&](const std::string& document) {
        const auto& model=live.open_part(document)->session.document();
        const auto sketch=std::ranges::find(model.sketches,owner,&sketcher::Sketch::id);
        const auto dimension=std::ranges::find(sketch->dimensions,key.substr(10),&sketcher::SketchDimension::id);
        return sketcher::dimension_display_value(*dimension,sketch->plane);
    };
    require(std::abs(native_length(id)-10.5)<1e-10&&std::abs(native_length(variant)-20.25)<1e-10,
        "Fractional Family fixture did not establish its generic/member dimensions");
    // A metadata-only member edit must restore the exact generic dimension.
    auto edited=live.open_part(variant)->session.document();edited.name="Renamed member";
    live.open_part(variant)->session.commit(edited,live.open_part(variant)->session.calculated_boundaries());
    require(native_length(id)==10.5&&native_length(variant)==20.25,
        "Family metadata edit truncated the fractional generic dimension");
    edited=live.open_part(variant)->session.document();
    require(workspace::assign_driving_dimension(edited,table.bindings.at("Length"),22.75),
        "Fractional Family fixture lost its driving dimension");
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,edited,nullptr,{true});
    live.open_part(variant)->session.commit(edited,std::move(calculated));
    require(workspace::family_table(live,id).instances.front().values.at("Length")=="22.75"&&
        native_length(id)==10.5&&native_length(variant)==22.75,
        "Fractional Family edit lost canonical values or modified its generic");
    require(workspace::step_document_history(live,variant,workspace::HistoryDirection::Undo)&&
        native_length(id)==10.5&&native_length(variant)==20.25,"Fractional Family Undo changed dimensions");
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Redo)&&
        native_length(id)==10.5&&native_length(variant)==22.75,"Fractional Family Redo changed dimensions");
    const auto table_before=workspace::family_table(live,id);
    for(const auto unit:{"in","cm","m","mm"}) {
        const auto before=live.open_part(id)->session.document().serialized();
        const auto base_shape=live.open_part(id)->session.calculated_boundaries().back().kernel_shape;
        const auto member_shape=live.open_part(variant)->session.calculated_boundaries().back().kernel_shape;
        auto settings=workspace::file_settings(live,id);settings.units["Length"]=unit;
        settings.units["Angle"]=std::string(unit)=="mm"?"deg":"rad";
        const auto change=workspace::set_file_settings(live,kernel,id,settings);
        require(change.changed&&!change.calculated&&workspace::family_table(live,id)==table_before&&
            native_length(id)==10.5&&native_length(variant)==22.75,
            "Changing Family units scaled native dimensions or table values");
        require(live.open_part(id)->session.calculated_boundaries().back().kernel_shape==base_shape&&
            live.open_part(variant)->session.calculated_boundaries().back().kernel_shape==member_shape,
            "Changing Family units recalculated unchanged geometry");
        for(const auto& document:{id,variant}) {
            const auto& model=live.open_part(document)->session.document();
            const auto& annotation=*std::ranges::find(std::ranges::find(model.sketches,owner,&sketcher::Sketch::id)->dimensions,key.substr(10),&sketcher::SketchDimension::id);
            require(annotation.value_unit.empty()&&annotation.tolerance_mode=="deviations"&&annotation.upper_tolerance=="0.0254"&&annotation.lower_tolerance=="0.0127"&&annotation.annotation_decimals==4,
                "Family unit conversion rewrote a manufacturing specification");
        }
        require(live.open_part(variant)->session.document().document_units==settings.units,
            "Family member did not inherit generic units");
        const auto references=workspace::family_references(live,id);
        const auto found=std::ranges::find_if(references,[&](const auto& r){return r.binding==table.bindings.at("Length");});
        require(found!=references.end()&&found->value=="10.5"&&found->unit==unit&&
            found->native_scale==document::length_unit_mm(unit),"Family catalog lost native value or presentation units");
        require(workspace::step_document_history(live,id,workspace::HistoryDirection::Undo)&&
            live.open_part(id)->session.document().serialized()==before,"Family units Undo was not atomic");
        require(workspace::step_document_history(live,variant,workspace::HistoryDirection::Redo)&&
            live.open_part(variant)->session.document().document_units==settings.units,"Family units Redo lost member settings");
    }
    const auto saved=workspace::prepare_document_save(live,id,directory/"fractional.prtz").write();
    static_cast<void>(workspace::complete_document_save(live,saved));
    std::vector<kernel::BodyResult> cache;
    auto reopened=document::PartDocument::load(directory/"fractional.prtz",&cache);
    require(std::abs(test::profile_dimension(reopened,*reopened.find_container(box.id),0)-10.5)<1e-9,
        "Fractional generic changed on native reopen");
    const auto member=workspace::family_part_source(reopened,cache,variant);
    require(std::abs(test::profile_dimension(member,*member.find_container(box.id),0)-22.75)<1e-9&&
        std::abs(test::measured_volume(kernel,cache.back())-22.75*8*6)<1e-8,"Fractional member changed on native reopen");
}
void panel_hem_test(const kernel::OcctKernel& engine,const fs::path& directory) {
    using Profile=kernel::PanelHem::Profile;
    for(const auto profile:{Profile::Flat,Profile::Wedge,Profile::Rope}) {
        workspace::Workspace live;
        auto part=document::PartDocument::create_default();
        auto skin=test::rectangular_feature(part,{40.,.7,100.});
        part.history={skin};
        part.resolve_constructions();
        const auto input=engine.evaluate_history(part.kernel_operations()).back();
        const auto& mesh=input.mesh;
        const auto edge=std::ranges::find_if(mesh.edges,[](const auto& e) {
            return e.edge_treatment_side_references.size()==2&&e.points.size()>=2&&
                std::ranges::all_of(e.points,[](auto p){return std::abs(p.x+20)<1.e-6&&std::abs(p.y+.35)<1.e-6;});
        });
        require(edge!=mesh.edges.end(),"Panel edge missing");
        auto hem=document::create_surface_thicken();
        auto& parameters=hem.surface_thicken;
        for(const auto& f:mesh.triangle_references) {
            if(f.surface&&std::abs(f.surface->axis.y)>.99&&
               (f==edge->edge_treatment_side_references[0]||f==edge->edge_treatment_side_references[1]))
                parameters.face={f.owner_id,f.semantic_key,{}};
        }
        require(parameters.face.valid(),"Hem skin missing");
        parameters.hem=kernel::PanelHem{profile,1,12.,1.4,90.,edge->reference};
        parameters.thickness=.7;
        part.history.push_back(hem);
        part.resolve_constructions();
        const auto id=part.document_id;
        live.add_part(part,engine.evaluate_history(part.kernel_operations()));
        document::FamilyTable table;table.columns={"Stage"};
        table.bindings["Stage"]={"dimension",hem.id,"parameter:hem_stage"};
        table.instances={{"Open",{{"Stage","1"}}},{"Prehem",{{"Stage","2"}}},{"Closed",{{"Stage","3"}}}};
        static_cast<void>(workspace::set_family_table(live,id,table));
        const auto& base=live.open_part(id)->session;
        const auto file=directory/("hem-"+std::to_string(static_cast<int>(profile))+".prtz");
        base.document().save(file,base.calculated_boundaries());
        const auto loaded=document::PartDocument::load(file);
        require(loaded.find_container(hem.id)->surface_thicken==parameters,"Hem face/edge or section changed at reload");
        int stage=0;
        for(const auto& row:table.instances) {
            const auto member=workspace::open_family_instance(live,engine,id,row.name,false);
            const auto& variant=live.open_part(member)->session.document();
            const auto* feature=variant.find_container(hem.id);
            ++stage;
            require(feature&&feature->surface_thicken.hem&&feature->surface_thicken.hem->stage==stage,"Hem family stage mismatch");
            require(std::abs(volume(engine,live,member)-3640.)<1.e-4,"Panel and hem changed developed length");
            const auto& h=*feature->surface_thicken.hem;
            const auto spans=kernel::panel_hem_section(h,.7);
            const auto tip=std::ranges::find(spans,"tip",&kernel::HemSpan::key);
            require(tip!=spans.end()&&parameters.hem->edge==h.edge,"Hem tip or station identity lost");
            if(stage==3)require(std::abs(tip->last.y-2.1)<1.e-8,"Closed hem clearance");
        }
        auto changed=loaded;
        auto& edited=changed.find_container(hem.id)->surface_thicken;
        edited.hem->opening=75.;
        const auto shape=engine.evaluate_history(changed.kernel_operations()).back();
        require(std::abs(test::measured_volume(engine,shape)-3640.)<1.e-4,"Custom opening volume");
        const auto spans=kernel::panel_hem_section(*edited.hem,.7);
        const auto land=std::ranges::find(spans,"outer:land",&kernel::HemSpan::key);
        require(land!=spans.end()&&std::abs(std::atan2(land->last.y-land->first.y,
            land->first.x-land->last.x)-75.*std::numbers::pi/180.)<1.e-9,"Opening angle relative to skin");
        edited.hem->developed=.1;
        bool rejected=false;
        try{document::validate_surface_thicken_parameters(edited);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Impossible hem accepted");
        edited.hem->developed=12.;edited.hem->edge.semantic_key="missing";
        rejected=false;
        try{static_cast<void>(engine.evaluate_history(changed.kernel_operations()));}catch(const std::exception&){rejected=true;}
        require(rejected,"Lost hem edge was silently replaced");
    }
    // A circular rim exercises a changing surface normal at every station.
    // Check the volume independently using the radial first moment of the
    // annular-sector nose and rectangular land (Pappus's centroid theorem).
    auto sleeve=document::PartDocument::create_default();
    const double r=100.,g=1.4,t=.7,L=12.;
    auto barrel=test::circular_feature(sleeve,r,100.);
    static_cast<void>(sleeve.sketches.back().add_circle(0,0,r-t));
    sleeve.history={barrel};sleeve.resolve_constructions();
    const auto input=engine.evaluate_history(sleeve.kernel_operations()).back();
    const auto& mesh=input.mesh;
    const auto skin=std::ranges::find_if(mesh.triangle_references,[&](const auto& f){
        return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&
            std::abs(f.surface->radius-r)<1.e-7;
    });
    require(skin!=mesh.triangle_references.end(),"Cylindrical skin missing");
    const auto rim=std::ranges::find_if(mesh.edges,[&](const auto& e){
        return !e.parameter_seam&&e.points.size()>2&&std::abs(e.points.front().z-100)<1.e-6&&
            std::ranges::find(e.edge_treatment_side_references,*skin)!=e.edge_treatment_side_references.end();
    });
    require(rim!=mesh.edges.end(),"Cylindrical rim missing");
    auto hem=document::create_surface_thicken();
    hem.surface_thicken.face={skin->owner_id,skin->semantic_key,{}};
    hem.surface_thicken.hem=kernel::PanelHem{Profile::Flat,1,L,g,75.,rim->reference};
    hem.surface_thicken.thickness=t;
    sleeve.history.push_back(hem);sleeve.resolve_constructions();
    for(double angle:{75.,90.,110.}){
        sleeve.history.back().surface_thicken.hem->opening=angle;
        const double a=angle*std::numbers::pi/180.,nose=(g+t)/2.,land=L-nose*a;
        // Measure from the outer skin. The centre of the nose lies one
        // outer radius below it. The mid-gauge radius sets the arc length.
        const double moment=(nose+t/2)*t*L-std::sin(a)*(std::pow(g/2+t,3)-std::pow(g/2,3))/3.
            -t*land*nose*std::cos(a)+.5*t*land*land*std::sin(a);
        const double expected=std::numbers::pi*(r*r-(r-t)*(r-t))*100.+2*std::numbers::pi*(r*t*L-moment);
        const auto result=engine.evaluate_history(sleeve.kernel_operations()).back();
        require(std::abs(test::measured_volume(engine,result)-expected)<1.e-4,"Cylindrical hem radial moment");
    }
    sleeve.history.back().surface_thicken.face.semantic_key="missing";
    bool lost=false;
    try{static_cast<void>(engine.evaluate_history(sleeve.kernel_operations()));}catch(const std::exception&){lost=true;}
    require(lost,"Missing skin was silently replaced");
    std::cout<<"Panel hem: 9 Family states, 3 angled straight returns and 3 circular returns passed"<<std::endl;
}
void bend_state_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    workspace::Workspace live;auto part=document::PartDocument::create_default();
    auto bend=document::PartDocument::create_sketch_container();bend.feature_kind=document::FeatureKind::Bend;
    auto start=sketcher::Sketch::create_default();start.owner_container_id=bend.id;
    static_cast<void>(start.add_segment(0,0,40,0));bend.bend.sketch_id=start.id;
    auto unfold=document::PartDocument::create_sketch_container();unfold.feature_kind=document::FeatureKind::Unbend;unfold.name="Unbend";
    part.history={bend,unfold};part.sketches={start};part.resolve_constructions();
    const auto id=part.document_id;live.add_part(part,kernel.evaluate_history(part.kernel_operations()));
    const auto references=workspace::family_references(live,id);
    require(std::ranges::none_of(references,[](const auto& r){return r.binding.semantic_key=="parameter:unbend";}),"Obsolete profile state is still a Family parameter");
    document::FamilyTable table;table.columns={"Developed"};table.bindings["Developed"]={"feature",unfold.id,{}};
    table.instances={{"Folded",{{"Developed","no"}}},{"Flat",{{"Developed","yes"}}},{"Inherited",{}}};
    static_cast<void>(workspace::set_family_table(live,id,table));
    const auto folded=workspace::open_family_instance(live,kernel,id,"Folded",false);
    const auto flat=workspace::open_family_instance(live,kernel,id,"Flat",false);
    const auto inherited=workspace::open_family_instance(live,kernel,id,"Inherited",false);
    for(const auto& member:{folded,flat,inherited}) {
        const auto& variant=live.open_part(member)->session.document();
        const auto* variant_bend=variant.find_container(bend.id);
        const auto* variant_unfold=variant.find_container(unfold.id);
        const auto variant_sketch=std::ranges::find(variant.sketches,start.id,&sketcher::Sketch::id);
        require(variant_bend&&variant_unfold&&variant_sketch!=variant.sketches.end()&&
            variant_bend->id==bend.id&&variant_bend->feature_id==bend.feature_id&&
            variant_bend->bend.sketch_id==start.id&&variant_unfold->id==unfold.id&&
            variant_sketch->segments.front().id==start.segments.front().id,
            "Family Table changed Bend, Unbend, Sketch or source-curve identity");
    }
    const auto enabled=[&](const std::string& owner){return !live.open_part(owner)->session.document().find_container(unfold.id)->suppressed;};
    require(enabled(id)&&!enabled(folded)&&enabled(flat)&&enabled(inherited),"Family Unbend feature presence was not independent");
    static_cast<void>(workspace::set_part_history_suppressed(live,flat,kernel,unfold.id,true));
    require(enabled(id)&&!enabled(flat),"Editing instance state changed the generic Unbend");
    static_cast<void>(workspace::set_part_history_suppressed(live,id,kernel,unfold.id,true));
    require(!enabled(id)&&!enabled(folded)&&!enabled(flat)&&!enabled(inherited),"Unbend presence override or inheritance was lost");
    const auto path=directory/"bend-state.prtz";const auto* generic=live.open_part(id);
    generic->session.document().save(path,generic->session.calculated_boundaries());
    std::vector<kernel::BodyResult> cache;auto cold=document::PartDocument::load(path,&cache);
    const auto reopened=workspace::family_part_source(cold,cache,flat);
    require(reopened.find_container(unfold.id)->suppressed&&cold.find_container(unfold.id)->suppressed,"Cold Family state changed");
    auto bad=table;bad.instances.front().values["Developed"]="2";bool rejected=false;
    try {static_cast<void>(workspace::set_family_table(live,id,bad));}catch(const std::exception&){rejected=true;}
    require(rejected,"Invalid Family presence accepted");
}
void unbend_family_draft_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    workspace::Workspace live;auto part=document::PartDocument::create_default();part.name="bracket";
    auto bend=document::PartDocument::create_sketch_container();bend.feature_kind=document::FeatureKind::Bend;bend.name="Bend";
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=bend.id;
    static_cast<void>(sketch.add_segment(0,0,40,0));bend.bend.sketch_id=sketch.id;
    auto unfold=document::PartDocument::create_sketch_container();unfold.feature_kind=document::FeatureKind::Unbend;unfold.name="Unbend";
    auto back=document::PartDocument::create_sketch_container();back.feature_kind=document::FeatureKind::BendBack;back.name="Bend Back";
    part.history={bend,unfold,back};part.sketches={sketch};part.resolve_constructions();
    const auto id=part.document_id;const auto path=directory/"unbend-family.prtz";
    live.add_part(part,kernel.evaluate_history(part.kernel_operations()),path);
    document::FamilyTable initial;initial.columns={"Unbend"};initial.bindings["Unbend"]={"feature",bend.id,{}};
    initial.instances={{"bracket_flat",{{"Unbend","yes"}}}};
    initial.instances.front().labels={{"cs","Konzola"}};
    static_cast<void>(workspace::set_family_table(live,id,initial));initial=workspace::family_table(live,id);
    const auto before=live.open_part(id)->session.document().serialized();
    const auto revision=live.open_part(id)->session.revision(),calls=kernel::body_calculation_count.load();
    auto draft=workspace::prepare_unbend_family_table(live,id,unfold.id,"bracket_flat");
    require(live.open_part(id)->session.revision()==revision&&live.open_part(id)->session.document().serialized()==before&&
        kernel::body_calculation_count.load()==calls,"Preparing/cancelling a flat variant changed or calculated the document");
    require(draft.instances.front()==initial.instances.front()&&draft.instances.back().name=="bracket_flat_2"&&
        draft.columns==std::vector<std::string>{"Unbend","Unbend (2)"}&&draft.instances.back().values.at("Unbend (2)")=="yes",
        "Flat variant draft overwrote an existing row/column or failed to enable Unbend");
    require(workspace::set_family_table(live,id,draft),"Flat variant did not commit");
    const auto committed=workspace::family_table(live,id);
    require(live.open_part(id)->session.undo()&&workspace::family_table(live,id)==initial,"Flat variant did not undo in one transaction");
    require(live.open_part(id)->session.redo()&&workspace::family_table(live,id)==committed,"Flat variant redo lost row identity");
    require(kernel::body_calculation_count.load()==calls,"Flat variant metadata/Undo/Redo calculated material");
    const auto member=workspace::open_family_instance(live,kernel,id,"bracket_flat_2",false);
    const auto& model=live.open_part(member)->session.document();
    require(model.history.size()==3&&model.history[1].id==unfold.id&&model.history[2].id==back.id&&
        !model.find_container(unfold.id)->suppressed&&!model.find_container(back.id)->suppressed,
        "Flat variant rearranged or suppressed downstream history");
    require(std::abs(volume(kernel,live,id)-volume(kernel,live,member))<1e-8,"Ordinary downstream Bend Back calculation changed");
    const auto inherited=workspace::prepare_unbend_family_table(live,member,unfold.id,"derived_flat");
    require(inherited.columns==committed.columns&&inherited.instances.back().values==committed.instances.back().values,
        "Draft from a Family member lost its overrides or duplicated the selected column");
    bool rejected=false;
    try{static_cast<void>(workspace::prepare_unbend_family_table(live,id,bend.id,"bad"));}catch(const std::invalid_argument&){rejected=true;}
    require(rejected&&workspace::family_table(live,id)==committed,"Non-Unbend draft changed the Family table");
    const auto* generic=live.open_part(id);generic->session.document().save(path,generic->session.calculated_boundaries());
    std::vector<kernel::BodyResult> cache;const auto cold=document::PartDocument::load(path,&cache);
    const auto reopened=workspace::family_part_source(cold,cache,member);
    require(document::parse_family_table(cold.family_table)==committed&&reopened.history[2].id==back.id&&
        !reopened.find_container(back.id)->suppressed,"Flat variant native reopen changed table or downstream history");
    auto drawing=drawing::DrawingDocument::create_default();drawing.source_document_id=id;drawing.source_path=path;
    workspace::select_family_drawing_source(drawing,live,drawing.sheets.front().id,member);
    require(drawing.sheets.front().selected_source_document_id==member,"Flat variant cannot be selected for a Drawing");
    // A downstream feature retaining an unresolved geometry reference uses the
    // ordinary permissive history calculation, without any shortcut repair.
    auto broken=part;
    auto failed=document::PartDocument::create_fillet_container({{bend.id,"missing-edge",{}}});
    broken.history.push_back(failed);
    workspace::Workspace unresolved;
    unresolved.add_part(broken,workspace::calculate_part_with_resolved_references(kernel,broken));
    auto broken_draft=workspace::prepare_unbend_family_table(unresolved,id,unfold.id,"unresolved_flat");
    static_cast<void>(workspace::set_family_table(unresolved,id,std::move(broken_draft)));
    const auto broken_id=workspace::open_family_instance(unresolved,kernel,id,"unresolved_flat",false);
    const auto* broken_member=unresolved.open_part(broken_id);
    require(!broken_member->session.document().find_container(failed.id)->suppressed&&
        broken_member->session.document().find_container(failed.id)->edge_treatment==failed.edge_treatment&&
        broken_member->session.calculated_boundaries().back().calculation_errors.contains(failed.id),
        "Flat variant hid/repaired a broken downstream reference instead of retaining its calculation error");
    static_cast<void>(workspace::regenerate_part(unresolved,kernel,broken_id));
    require(unresolved.open_part(broken_id)->session.calculated_boundaries().back().calculation_errors.contains(failed.id),
        "Explicit regeneration lost the failed downstream definition");
    const auto broken_path=directory/"unresolved-family.prtz";const auto* broken_generic=unresolved.open_part(id);
    broken_generic->session.document().save(broken_path,broken_generic->session.calculated_boundaries());
    const auto cold_broken=document::PartDocument::load(broken_path,&cache);
    const auto cold_member=workspace::family_part_source(cold_broken,cache,broken_id);
    require(cold_member.find_container(failed.id)&&cache.back().calculation_errors.contains(failed.id),
        "Native reopen lost the unresolved Family member and its error");
}
void component_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    workspace::Workspace live;auto part=document::PartDocument::create_default();part.name="Family component";
    const auto root=part.document_id;auto box=zima::test::rectangular_feature(part,{10,8,6});part.history={box};const auto [length_owner,length_key]=test::family_length_binding(part,box);
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Body"));graph.insert({document::PartHistoryKind::Feature,box.id});part.set_body_history(graph);part.synchronize_dimension_identifiers();
    const auto file=directory/"component-family.prtz";live.add_part(part,kernel.evaluate_history(part.kernel_operations()),file);
    document::FamilyTable table;table.columns={"Length","Stock"};table.bindings["Length"]={"dimension",length_owner,length_key};table.bindings["Stock"]={"feature",box.id,{}};
    table.instances={{"Long",{{"Length","20"}}},{"Short",{{"Length","5"}}},{"Empty",{{"Stock","no"}}}};
    static_cast<void>(workspace::set_family_table(live,root,table));
    auto assembly=assembly::AssemblyDocument::create_default();const auto owner=assembly.document_id;const auto assembly_file=directory/"component-owner.asmz";live.add_assembly(assembly,assembly_file);live.display_top_level(owner);live.activate(owner);
    const auto long_id=workspace::open_family_instance(live,kernel,root,"Long",false);
    const auto short_id=workspace::open_family_instance(live,kernel,root,"Short",false);
    const auto empty_id=workspace::open_family_instance(live,kernel,root,"Empty",false);
    require(live.active_document_id()==owner&&live.displayed_document_id()==owner,"Variant selection changed the insertion context");
    const auto first=workspace::insert_component(live,owner,root),second=workspace::insert_component(live,owner,root,"Custom occurrence");
    auto placed=live.open_assembly(owner)->session.document();auto* moving=placed.find_occurrence(first);moving->placement.x=25;moving->value_locks.insert("x");
    assembly::ComponentPlacementReference mate;mate.component_reference={assembly::MateReferenceKind::Face,assembly::InstancePath{}.child(first),root+":origin","origin:plane:xy"};mate.target_reference={assembly::MateReferenceKind::Face,assembly::InstancePath{}.child(second),root+":origin","origin:plane:xy"};moving->placement_references.push_back(mate);placed.calculate_placement_references();live.open_assembly(owner)->session.commit(placed);
    require(workspace::replace_component(live,kernel,owner,first,long_id),"Replace failed");
    const auto& replaced=live.open_assembly(owner)->session.document();const auto* changed=replaced.find_occurrence(first);
    require(changed->source_document_id==long_id&&changed->source_path==file&&
        std::abs(test::measured_volume(kernel,changed->calculated_source.get())-960)<1e-8,
        "Replace selected the wrong variant");
    require(std::abs(changed->placement.x-placed.find_occurrence(first)->placement.x)<1e-8,"Replace moved an unconstrained coordinate");
    require(changed->visible==placed.find_occurrence(first)->visible&&changed->value_locks==placed.find_occurrence(first)->value_locks,"Replace lost occurrence flags or locks");
    require(changed->placement_references.size()==1&&replaced.resolve_plane(changed->placement_references[0].component_reference).status==assembly::MateStatus::Valid,"Replace lost the origin mate");
    require(replaced.find_occurrence(second)->source_document_id==root&&replaced.find_occurrence(second)->name=="Custom occurrence","Replace changed another occurrence");
    require(workspace::step_document_history(live,owner,workspace::HistoryDirection::Undo)&&live.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==root,"Replace is not one Undo step");
    require(workspace::step_document_history(live,owner,workspace::HistoryDirection::Redo)&&live.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==long_id,"Replace Redo lost identity");
    auto cwd=directory;command_host::Host host(live,kernel,cwd);
    const auto cli=host.execute({{"command","component.replace"},{"arguments",{{"source",root},{"instance_path",assembly::InstancePath{}.child(first).encoded()}}}});
    require(cli.ok&&live.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==root,"CLI cannot replace an instance by the generic");
    static_cast<void>(workspace::replace_component(live,kernel,owner,first,long_id));
    static_cast<void>(workspace::replace_component(live,kernel,owner,second,short_id));
    {
        auto bom_live=live;
        const auto rows=[&]{return workspace::build_bom_rows_for_source(owner,assembly_file,&bom_live);};
        require(rows().size()==2,"Ordinary Family variants no longer have separate BOM items");
        auto pending=bom_live.open_assembly(owner)->session.document();
        pending.find_occurrence(first)->bom_ignore_variant=true;
        bom_live.open_assembly(owner)->session.commit(pending);
        require(rows().size()==2,"BOM option changed an unchecked occurrence");
        pending.find_occurrence(second)->bom_ignore_variant=true;
        bom_live.open_assembly(owner)->session.commit(pending);
        const auto grouped=rows();
        require(grouped.size()==1&&grouped.front().quantity==2&&grouped.front().name=="component-family"&&
            grouped.front().source_document_id==root&&grouped.front().occurrence_paths.size()==2,
            "Filename BOM failed to merge detail variants or lost balloon occurrence paths");
        drawing::DrawingSheet sheet;sheet.bom_source_document_id=owner;sheet.bom_rows=grouped;
        drawing::DrawingView view;view.source_document_id=owner;
        for(const auto& occurrence:{first,second})
            require(drawing::balloon_bom_row(sheet,view,{box.id,"face",assembly::InstancePath{}.child(occurrence).encoded()})==&sheet.bom_rows.front(),
                "Merged BOM item did not resolve both occurrence balloons");
        require(pending.find_occurrence(first)->source_document_id==long_id&&pending.find_occurrence(second)->source_document_id==short_id,
            "BOM grouping replaced actual variants");
        pending.find_occurrence(second)->source_path=directory/"different-filename.prtz";
        bom_live.open_assembly(owner)->session.commit(pending);
        require(rows().size()==2,"BOM merged differently named files by document identity");
    }
    // Missing feature topology keeps the new variant and the repairable old reference.
    auto face_mate=live.open_assembly(owner)->session.document();auto& row=face_mate.find_occurrence(first)->placement_references.front();
    for(const auto& ref:live.open_part(long_id)->session.calculated_boundaries().back().mesh.original_references.triangle_references)
        if(ref.owner_id==box.id){row.component_reference.owner_id=ref.owner_id;row.component_reference.semantic_key=ref.semantic_key;break;}
    require(row.component_reference.owner_id==box.id&&face_mate.resolve_plane(row.component_reference).status==assembly::MateStatus::Valid,"Missing-reference fixture lacks an original face");
    face_mate.calculate_placement_references();live.open_assembly(owner)->session.commit(face_mate);const auto before_failure=live.open_assembly(owner)->session.revision();
    // Library copies need distinct document IDs while retaining local topology
    // identities for Replace. A filename alone cannot disambiguate open sources.
    {
        auto audit=live;
        bool duplicate_rejected=false;
        try {audit.add_part(part,{},directory/"duplicate-document-id.prtz");}
        catch(const std::invalid_argument&) {duplicate_rejected=true;}
        require(duplicate_rejected,"Workspace accepted a second file with the same document identity");
        const auto copy_file=directory/"library-copy.prtz";
        static_cast<void>(audit.save_copy(root,copy_file,{}));
        std::vector<kernel::BodyResult> copy_cache;
        auto copied=document::PartDocument::load(copy_file,&copy_cache);
        const auto copy_id=copied.document_id;
        require(copy_id!=root&&copied.find_container(box.id),"Save Copy failed to separate document and local geometry identities");
        audit.add_part(std::move(copied),std::move(copy_cache),copy_file);
        const auto original_reference=face_mate.find_occurrence(first)->placement_references.front();
        require(workspace::replace_component(audit,kernel,owner,first,copy_id),"Replace by independent library copy failed");
        const auto& result=audit.open_assembly(owner)->session.document();
        const auto* occurrence=result.find_occurrence(first);
        require(occurrence->placement_references.front()==original_reference&&
            result.resolve_plane(occurrence->placement_references.front().component_reference).status==assembly::MateStatus::Valid,
            "Replace by independent copy lost the original face reference");
        require(std::abs(test::measured_volume(kernel,occurrence->calculated_source.get())-480)<1e-8&&
            std::abs(test::measured_volume(kernel,result.find_occurrence(second)->calculated_source.get())-240)<1e-8,
            "Independent sources with shared topology IDs confused their geometry");
        require(workspace::step_document_history(audit,owner,workspace::HistoryDirection::Undo)&&
            audit.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==long_id,
            "Independent-copy Replace did not undo");
        require(workspace::step_document_history(audit,owner,workspace::HistoryDirection::Redo)&&
            audit.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==copy_id,
            "Independent-copy Replace did not redo");
        const auto source_saved=workspace::prepare_document_save(audit,root,file).write();
        static_cast<void>(workspace::complete_document_save(audit,source_saved));
        const auto audit_file=directory/"library-replace-audit.asmz";
        const auto assembly_saved=workspace::prepare_document_save(audit,owner,audit_file).write();
        static_cast<void>(workspace::complete_document_save(audit,assembly_saved));
        const auto cold_copy=assembly::AssemblyDocument::load(audit_file);
        const auto* reopened_copy=cold_copy.find_occurrence(first);
        require(reopened_copy->source_document_id==copy_id&&
            cold_copy.resolve_plane(reopened_copy->placement_references.front().component_reference).status==assembly::MateStatus::Valid&&
            std::abs(test::measured_volume(kernel,reopened_copy->calculated_source.get())-480)<1e-8&&
            std::abs(test::measured_volume(kernel,cold_copy.find_occurrence(second)->calculated_source.get())-240)<1e-8,
            "Save/reopen confused copied-source geometry or lost its face mate");
        std::cout<<"Library copy: distinct document IDs, preserved face mate, isolated geometry, Replace Undo/Redo and cold reopen passed\n";
    }
    require(workspace::replace_component(live,kernel,owner,first,empty_id),"Missing mate geometry blocked Replace");
    const auto& missing=live.open_assembly(owner)->session.document();const auto* unresolved=missing.find_occurrence(first);
    require(missing.resolve_plane(unresolved->placement_references.front().component_reference).status==assembly::MateStatus::MissingReference&&unresolved->placement_references==face_mate.find_occurrence(first)->placement_references&&live.open_assembly(owner)->session.revision()>before_failure,"Replace discarded or rebound the missing mate reference");
    require(workspace::step_document_history(live,owner,workspace::HistoryDirection::Undo)&&live.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==long_id,"Unresolved Replace cannot be undone");
    const auto saved=workspace::prepare_document_save(live,root,file).write();static_cast<void>(workspace::complete_document_save(live,saved));
    const auto saved_assembly=workspace::prepare_document_save(live,owner,assembly_file).write();static_cast<void>(workspace::complete_document_save(live,saved_assembly));
    workspace::Workspace cold;cold.add_assembly(assembly::AssemblyDocument::load(assembly_file),assembly_file);cold.refresh_source_geometry();
    const auto& reopened=cold.open_assembly(owner)->session.document();
    require(reopened.find_occurrence(first)->source_name=="Long"&&reopened.find_occurrence(second)->source_name=="Short"&&
        reopened.occurrence_snapshot()[1].source_name=="Short",
        "Cold Assembly lost native variant names or substituted a custom occurrence alias");
    require(std::abs(test::measured_volume(kernel,reopened.find_occurrence(first)->calculated_source.get())-960)<1e-8&&
        std::abs(test::measured_volume(kernel,reopened.find_occurrence(second)->calculated_source.get())-240)<1e-8,
        "Cold Assembly confused two members in one file");
    const auto snapshot=reopened.find_occurrence(first)->calculated_source;cold.refresh_source_geometry();require(snapshot.shares_with(cold.open_assembly(owner)->session.document().find_occurrence(first)->calculated_source),"Unchanged display rebuilt the variant source");
    const auto opened=workspace::open_component_source(cold,owner,assembly::InstancePath{}.child(first));
    require(opened.document_id==long_id&&cold.open_part(root)&&cold.open_part(long_id),"Cold component Open did not load its parent and selected member");
    auto edited=cold.open_part(root)->session.document();zima::test::profile_dimension(edited,*edited.find_container(box.id),1)=9;cold.open_part(root)->session.commit(edited,kernel.evaluate_history(edited.kernel_operations()));
    cold.refresh_source_geometry();require(std::abs(test::measured_volume(kernel,
        cold.open_assembly(owner)->session.document().find_occurrence(second)->calculated_source.get())-270)<1e-8,
        "Closed member ignored unsaved open-parent geometry");
    // A family Assembly can itself contain Part variants and be inserted cold.
    document::FamilyTable assembly_table;assembly_table.columns={"Second"};assembly_table.bindings["Second"]={"component",second,{}};assembly_table.instances={{"One component",{{"Second","no"}}}};
    static_cast<void>(workspace::set_family_table(live,owner,assembly_table));const auto assembly_variant=workspace::open_family_instance(live,kernel,owner,"One component",false);
    const auto family_saved=workspace::prepare_document_save(live,owner,assembly_file).write();static_cast<void>(workspace::complete_document_save(live,family_saved));
    auto top=assembly::AssemblyDocument::create_default();const auto top_id=top.document_id;const auto top_file=directory/"family-top.asmz";live.add_assembly(top,top_file);live.display_top_level(top_id);live.activate(top_id);
    const auto nested=workspace::insert_component(live,top_id,assembly_variant);const auto native_nested=workspace::insert_component(live,top_id,owner);
    const auto top_saved=workspace::prepare_document_save(live,top_id,top_file).write();static_cast<void>(workspace::complete_document_save(live,top_saved));
    workspace::Workspace nested_cold;nested_cold.add_assembly(assembly::AssemblyDocument::load(top_file),top_file);nested_cold.refresh_source_geometry();
    const auto nested_path=assembly::InstancePath{}.child(nested).child(second);
    require(nested_cold.resolve_occurrence(top_id,nested_path)->source_document_id==short_id&&nested_cold.occurrence_source_file(top_id,nested_path)==file,"Nested member lost its occurrence or native path");
    const auto opened_nested=workspace::open_component_source(nested_cold,top_id,assembly::InstancePath{}.child(nested));
    require(opened_nested.document_id==assembly_variant&&nested_cold.open_assembly(owner),"Cold Assembly member did not open with its parent");
    require(std::abs(test::measured_volume(kernel,nested_cold.open_assembly(assembly_variant)->session.document().find_occurrence(first)->calculated_source.get())-960)<1e-8,
        "Opening a cached Assembly family member did not hydrate its native Part source");
    nested_cold.activate(top_id);static_cast<void>(workspace::replace_component(nested_cold,kernel,top_id,nested,owner));
    require(nested_cold.open_assembly(top_id)->session.document().find_occurrence(native_nested)->source_document_id==owner,"Nested replacement changed its sibling");
    {
        auto bom_live=live;auto pending=bom_live.open_assembly(top_id)->session.document();
        const auto before=pending.occurrence_snapshot();
        for(auto& occurrence:pending.components)occurrence.bom_ignore_variant=true;
        bom_live.open_assembly(top_id)->session.commit(pending);
        const auto rows=workspace::build_bom_rows_for_source(top_id,top_file,&bom_live);
        require(rows.size()==1&&rows.front().quantity==2&&rows.front().name=="component-owner"&&pending.occurrence_snapshot()==before,
            "Subassembly BOM option changed nested Tree identity or failed to group variants");
        const auto persisted=assembly::AssemblyDocument::from_serialized(pending.serialized());
        require(std::ranges::all_of(persisted.components,[](const auto& occurrence){return occurrence.bom_ignore_variant;}),
            "Subassembly occurrence BOM options did not persist");
    }
    bool cycle=false;try{nested_cold.activate(owner);static_cast<void>(workspace::insert_component(nested_cold,owner,assembly_variant));}catch(const std::exception&){cycle=true;}
    require(cycle,"Assembly accepted an instance of its own family as a child");
    auto replacement_workspace=live;replacement_workspace.activate(owner);
    auto other_part=document::PartDocument::create_default();other_part.history={zima::test::rectangular_feature(other_part)};
    const auto other_id=other_part.document_id;
    replacement_workspace.add_part(other_part,kernel.evaluate_history(other_part.kernel_operations()),directory/"different-part.prtz");
    const auto before_source=replacement_workspace.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id;
    require(workspace::replace_component(replacement_workspace,kernel,owner,first,other_id),"Unrelated Part source replacement was rejected");
    require(replacement_workspace.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==other_id&&
        replacement_workspace.open_assembly(owner)->session.document().find_occurrence(second)->source_document_id==short_id,
        "Source replacement changed the wrong occurrence");
    require(workspace::step_document_history(replacement_workspace,owner,workspace::HistoryDirection::Undo)&&
        replacement_workspace.open_assembly(owner)->session.document().find_occurrence(first)->source_document_id==before_source,
        "Unrelated source replacement did not undo atomically");
    auto other_assembly=assembly::AssemblyDocument::create_default();const auto other_assembly_id=other_assembly.document_id;
    replacement_workspace.add_assembly(other_assembly,directory/"different-assembly.asmz");
    replacement_workspace.activate(owner);
    require(workspace::replace_component(replacement_workspace,kernel,owner,first,other_assembly_id)&&
        replacement_workspace.open_assembly(owner)->session.document().find_occurrence(first)->source_kind==assembly::ComponentSourceKind::Assembly,
        "Source replacement did not switch Part to Assembly");
}
void family_test(const kernel::OcctKernel& kernel,const fs::path& directory) {
    auto base=document::PartDocument::create_default();base.name="Block";
    auto box=zima::test::rectangular_feature(base,{10,8,6});box.name="Stock";const auto [length_owner,length_key]=test::family_length_binding(base,box);
    auto cut=zima::test::rectangular_feature(base,{2,2,6});cut.placement.x=2;cut.name="Cut";cut.combine_mode=document::CombineMode::Subtract;
    auto other=zima::test::rectangular_feature(base,{2,2,2});other.placement.x=30;
    base.history={box,cut,other};document::BodyHistoryGraph graph;const auto first=graph.create_body("Main");
    graph.insert({document::PartHistoryKind::Feature,box.id});graph.insert({document::PartHistoryKind::Feature,cut.id});
    const auto second=graph.create_body("Second");graph.insert({document::PartHistoryKind::Feature,other.id});graph.activate({});base.set_body_history(graph);base.synchronize_dimension_identifiers();
    workspace::Workspace live;const auto id=base.document_id;
    auto cache=kernel.evaluate_history(base.kernel_operations());
    live.add_part(base,cache,directory/"base.prtz");require(std::abs(volume(kernel,live,id)-464)<1e-8,"Generic volume must be 480 - 24 + 8");
    {
        workspace::Workspace grouped;
        const auto path=directory/"grouped.prtz";
        grouped.add_part(base,cache,path);
        const auto& original=grouped.open_part(id)->session;
        workspace::group_features(grouped,id,{box.id,cut.id});
        const auto group=original.document().feature_groups.at(0);
        require(group.number==1&&group.members==std::vector<std::string>{box.id,cut.id}&&
            original.calculated_boundaries().back().kernel_shape==cache.back().kernel_shape,"Group changed Part geometry");
        workspace::ungroup_features(grouped,id,group.id);
        require(original.document().feature_groups.empty()&&
            workspace::step_document_history(grouped,id,workspace::HistoryDirection::Undo)&&
            original.document().feature_groups.at(0)==group&&
            workspace::step_document_history(grouped,id,workspace::HistoryDirection::Redo)&&
            original.document().feature_groups.empty()&&
            workspace::step_document_history(grouped,id,workspace::HistoryDirection::Undo),"Group Undo/Redo");
        document::FamilyTable modes;
        modes.columns={"Group","Hole"};
        modes.bindings={{"Group",{"group",group.id,{}}},{"Hole",{"feature",cut.id,{}}}};
        modes.instances={{"Off",{{"Group","no"},{"Hole","yes"}}},{"Solid",{{"Group","yes"},{"Hole","no"}}},
                         {"Both",{{"Group","yes"},{"Hole","yes"}}}};
        require(workspace::set_family_table(grouped,id,modes),"Part group binding");
        const auto& session=grouped.open_part(id)->session;
        session.document().save(path,session.calculated_boundaries());
        const auto restored=document::PartDocument::load(path);
        require(restored.feature_groups.at(0)==group&&
            document::parse_family_table(restored.family_table).bindings==modes.bindings,"Part group native reload");
        bool blocked=false;
        try{workspace::ungroup_features(grouped,id,group.id);}catch(const std::invalid_argument&){blocked=true;}
        require(blocked,"Ungroup orphaned a bound column");
        for(const auto& [name,expected]:std::map<std::string,double>{{"Off",8.},{"Solid",488.},{"Both",464.}}) {
            const auto key=workspace::open_family_instance(grouped,kernel,id,name,false);
            require(std::abs(volume(kernel,grouped,key)-expected)<1.e-7,"Part group mask did not preserve individual presence");
        }
    }
    const auto refs=workspace::family_references(live,id);
    const auto find=[&](const std::string& owner,const std::string& key){for(const auto& r:refs)if(r.binding.owner_id==owner&&r.binding.semantic_key==key)return r;throw std::runtime_error("Missing family reference");};
    const auto length=find(length_owner,length_key),presence=find(cut.id,""),body=find(second,"");
    require(length.name==base.dimension_identifiers.identifier(length_owner,length_key),"Family dimension must use its stable secondary name");
    document::FamilyTable table;table.columns={length.name,presence.name,body.name};
    for(const auto& r:{length,presence,body})table.bindings[r.name]=r.binding;
    table.instances={{"Long",{{length.name,"20"}}},{"No cut",{{length.name,"20"},{presence.name,"no"}}},{"One body",{{length.name,"20"},{body.name,"no"}}}};
    const auto original=live.open_part(id)->session.calculated_boundaries().back().kernel_shape;
    require(workspace::set_family_table(live,id,table),"Family set failed");
    table=workspace::family_table(live,id);
    const auto base_table=table;
    auto& localized=table.instances.front();localized.shared_name=false;
    localized.labels={{"cs","Dlouha"},{"en","Long version"},{"de","Lang"},{"fr","Longue"},{"ru","Long RU"}};
    require(localized.display_name("en")=="Long version"&&localized.display_name("missing")==localized.name,"Family label selection or fallback failed");
    auto shared=localized;shared.shared_name=true;
    require(shared.display_name("en")==shared.name&&shared.labels==localized.labels,"Shared labels changed saved translations");
    auto blank=localized;blank.labels["en"]="";require(blank.display_name("en")==blank.name,"Empty translation did not use base name");
    require(workspace::set_family_table(live,id,table),"Family labels did not commit");
    require(live.open_part(id)->session.calculated_boundaries().back().kernel_shape==original,"Label-only edit changed calculated geometry");
    require(live.open_part(id)->session.undo()&&workspace::family_table(live,id)==base_table,"Family label Undo changed values or IDs");
    require(live.open_part(id)->session.redo()&&workspace::family_table(live,id)==table,"Family label Redo lost translations");
    auto bad_language=table;bad_language.instances.front().labels["xx"]="Wrong";bool language_rejected=false;
    try{document::validate_family_table(bad_language,base.name);}catch(const std::invalid_argument&){language_rejected=true;}
    require(language_rejected,"Unsupported Family label language was accepted");
    require(!workspace::set_family_table(live,id,table),"Family no-op created history");
    require(live.open_part(id)->session.calculated_boundaries().back().kernel_shape==original,"Table editing calculated geometry");
    live.open_part(id)->session.undo();live.open_part(id)->session.undo();require(workspace::family_table(live,id).instances.empty(),"Family Undo failed");live.open_part(id)->session.redo();live.open_part(id)->session.redo();
    live.open_part(id)->session.document().save(directory/"base.prtz",cache);
    const auto loaded=document::PartDocument::load(directory/"base.prtz");require(document::parse_family_table(loaded.family_table)==table,"Family identities and references did not persist");
    const auto variant=workspace::open_family_instance(live,kernel,id,"Long");
    require(std::abs(volume(kernel,live,variant)-944)<1e-8 && std::abs(volume(kernel,live,id)-464)<1e-8,"Variant dimensions changed the generic or copied the wrong operand");
    require(workspace::open_family_instance(live,kernel,id,"Long")==variant && live.size()==2,"Opening a row duplicated its tab");
    auto* held_member=live.open_part(variant);
    const auto member_shape=held_member->session.calculated_boundaries().back().kernel_shape;
    auto relabeled=table;relabeled.instances.front().labels["en"]="Long revised";
    require(workspace::set_family_table(live,id,relabeled),"Open Family label edit did not commit");
    require(held_member->session.calculated_boundaries().back().kernel_shape==member_shape&&held_member->session.document().family.row_id==table.instances.front().id,
        "Label edit rebuilt an open member or changed its identity");
    require(!workspace::set_family_table(live,id,relabeled),"Unchanged localized Family Table created history");
    static_cast<void>(workspace::set_family_table(live,id,table));
    for(const auto& name:{"First rename","Second rename"}) {auto model=held_member->session.document();model.name=name;held_member->session.commit(std::move(model),held_member->session.calculated_boundaries());}
    require(workspace::family_table(live,id).instances.front().name=="Second rename","Repeated edits through the same open session lost family ownership");
    static_cast<void>(workspace::set_family_table(live,id,table));
    const auto previous_generation=live.open_part(variant)->session.data_generation();
    const auto previous_revision=live.open_part(variant)->session.revision();
    auto observing=assembly::AssemblyDocument::create_default();const auto observing_id=observing.document_id;live.add_assembly(observing);
    const auto observing_occurrence=live.insert_open_part(observing_id,variant,"Variant");
    auto revised=table;revised.instances.front().values[length.name]="22";
    static_cast<void>(workspace::set_family_table(live,id,revised));
    require(workspace::open_family_instance(live,kernel,id,"Long")==variant&&std::abs(volume(kernel,live,variant)-1040)<1e-8,"Opening an updated row did not regenerate its existing tab");
    bool nested_rejected=false;try {auto child=live.open_part(variant)->session.document();child.family_table=document::serialize_family_table(table);live.open_part(variant)->session.commit(std::move(child),live.open_part(variant)->session.calculated_boundaries());}catch(const std::exception&){nested_rejected=true;}
    require(nested_rejected,"An instance accepted its own nested Family Table");
    require(live.open_part(variant)->session.data_generation()>previous_generation&&live.open_part(variant)->session.revision()>previous_revision,"Family edit reset the instance revision or viewer generation");
    live.refresh_source_geometry();
    require(std::abs(test::measured_volume(kernel,
        live.open_assembly(observing_id)->session.document().find_occurrence(
            observing_occurrence)->calculated_source.get())-1040)<1e-8,
        "Assembly retained stale geometry after a family edit");
    static_cast<void>(workspace::close_document(live,observing_id,true));
    const auto no_cut=workspace::open_family_instance(live,kernel,id,"No cut");
    const auto one=workspace::open_family_instance(live,kernel,id,"One body");
    require(std::abs(volume(kernel,live,no_cut)-968)<1e-8,"Absent cut remains");
    require(std::abs(volume(kernel,live,one)-936)<1e-8,"Absent Body remains");
    auto edited=live.open_part(variant)->session.document();zima::test::profile_dimension(edited,*edited.find_container(box.id),0)=24;
    auto changed=workspace::calculate_part_with_resolved_references(kernel,edited,nullptr,{true});
    live.open_part(variant)->session.commit(edited,std::move(changed));
    require(workspace::family_table(live,id).instances.front().values.at(length.name)=="24","Instance edit did not update its parent table row");
    require(std::abs(zima::test::profile_dimension(live.open_part(id)->session.document(),*live.open_part(id)->session.document().find_container(box.id),0)-10)<1e-8,"Row override modified base dimension");
    require(std::abs(zima::test::profile_dimension(live.open_part(no_cut)->session.document(),*live.open_part(no_cut)->session.document().find_container(box.id),0)-20)<1e-8,"Row override changed sibling");
    edited=live.open_part(variant)->session.document();zima::test::profile_dimension(edited,*edited.find_container(box.id),1)=9;
    changed=workspace::calculate_part_with_resolved_references(kernel,edited,nullptr,{true});
    live.open_part(variant)->session.commit(edited,std::move(changed));
    for(const auto& member:{id,variant,no_cut,one})require(std::abs(zima::test::profile_dimension(live.open_part(member)->session.document(),*live.open_part(member)->session.document().find_container(box.id),1)-9)<1e-8,"Shared dimension did not update every family member");
    require(workspace::step_document_history(live,variant,workspace::HistoryDirection::Undo),"Instance Undo failed");
    for(const auto& member:{id,variant,no_cut,one})require(std::abs(zima::test::profile_dimension(live.open_part(member)->session.document(),*live.open_part(member)->session.document().find_container(box.id),1)-8)<1e-8,"Family Undo was not shared");
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Redo),"Parent Redo failed");
    require(std::abs(zima::test::profile_dimension(live.open_part(no_cut)->session.document(),*live.open_part(no_cut)->session.document().find_container(box.id),1)-9)<1e-8,"Family Redo was not shared");
    // A structural edit is common history, including a new subtractive feature.
    edited=live.open_part(variant)->session.document();
    auto added=zima::test::rectangular_feature(edited,{1,1,1});added.placement={1,1,1};added.combine_mode=document::CombineMode::Subtract;
    edited.history.push_back(added);auto added_graph=edited.body_history;added_graph.activate(first);added_graph.set_insertion_cursor(added_graph.find(first)->entries.size());added_graph.insert({document::PartHistoryKind::Feature,added.id});added_graph.activate({});edited.set_body_history(added_graph);
    changed=workspace::calculate_part_with_resolved_references(kernel,edited,nullptr,{true});
    live.open_part(variant)->session.commit(edited,std::move(changed));
    for(const auto& member:{id,variant,no_cut,one})require(live.open_part(member)->session.document().find_container(added.id)!=nullptr,"Instance feature was not shared with parent and siblings");
    require(workspace::step_document_history(live,variant,workspace::HistoryDirection::Undo),"Structural family Undo failed");
    for(const auto& member:{id,variant,no_cut,one})require(!live.open_part(member)->session.document().find_container(added.id),"Structural Undo left a member changed");
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Undo),"Width Undo failed");
    require(workspace::step_document_history(live,id,workspace::HistoryDirection::Undo),"Row Undo failed");
    static_cast<void>(workspace::set_family_table(live,id,table));
    require(std::abs(volume(kernel,live,variant)-944)<1e-8,"Restored family differs");
    bool separate=false;try{live.open_part(variant)->session.document().save(directory/"separate.prtz",live.open_part(variant)->session.calculated_boundaries());}catch(const std::exception&){separate=true;}
    require(separate&&!fs::exists(directory/"separate.prtz"),"Instance was saved as an independent native file");
    static_cast<void>(live.save_copy(variant,directory/"copy.prtz"));
    const auto independent=document::PartDocument::load(directory/"copy.prtz");
    require(independent.family.parent_id.empty()&&independent.document_id!=variant&&std::abs(zima::test::profile_dimension(independent,*independent.find_container(box.id),0)-20)<1e-8,"Save As did not create a detached copy of the current variant");
    const auto saved=workspace::prepare_document_save(live,variant,directory/"base.prtz").write();require(workspace::complete_document_save(live,saved),"Saving through instance failed");
    require(!workspace::document_needs_save(live,variant)&&!workspace::document_needs_save(live,id),"Family Save left inconsistent dirty state");
    std::vector<kernel::BodyResult> cold_cache;auto cold=document::PartDocument::load(directory/"base.prtz",&cold_cache);
    auto cold_variant=workspace::family_part_source(cold,cold_cache,variant);
    require(cold_variant.family.parent_id==id&&std::abs(test::measured_volume(kernel,cold_cache.back())-944)<1e-8,"Single native file did not retain evaluated instance");
    const auto [source_id,source_mesh]=workspace::read_drawing_source(nullptr,directory/"base.prtz",variant);
    require(source_id==variant&&!source_mesh.triangles.empty(),"Cold Drawing source did not resolve parent plus row");
    // Reverse Save Copy resolves a primary Family owner from the same native
    // packet as Drawing source loading, without calculating or opening it.
    auto member_drawing=drawing::DrawingDocument::create_default();
    member_drawing.source_document_id=variant;member_drawing.source_path=directory/"base.prtz";
    member_drawing.sheets.front().views.push_back(drawing::DrawingDocument::create_view(
        variant,member_drawing.source_path,source_mesh));
    const auto member_drawing_id=member_drawing.document_id;
    live.add_drawing(member_drawing,directory/"member.drwz");
    const auto verify_member_pair=[&](workspace::Workspace& owner,const fs::path& target) {
        const auto count=owner.size();const auto active=owner.active_document_id();
        require(owner.save_copy(member_drawing_id,target).size()==2,"Family Drawing did not produce a native pair");
        auto model_path=target;model_path.replace_extension(".prtz");
        std::vector<kernel::BodyResult> saved_cache;
        const auto model=document::PartDocument::load(model_path,&saved_cache);
        const auto copied=drawing::DrawingDocument::load(target);
        require(model.family.parent_id.empty()&&model.document_id!=variant&&
            !saved_cache.empty()&&std::abs(test::measured_volume(kernel,saved_cache.back())-944)<1e-8&&
            copied.source_document_id==model.document_id&&copied.source_path==model_path&&
            copied.sheets.front().views.front().source_document_id==model.document_id,
            "Family Drawing copy lost its evaluated variant or retained family ownership");
        require(owner.size()==count&&owner.active_document_id()==active,"Family Drawing copy changed the editing context");
    };
    verify_member_pair(live,directory/"open-member.drwz");
    workspace::Workspace cold_member;
    cold_member.add_drawing(member_drawing,directory/"member.drwz");
    verify_member_pair(cold_member,directory/"closed-member.drwz");
    require(live.remove(member_drawing_id),"Cannot retire the Family Drawing copy fixture");
    auto drawing=drawing::DrawingDocument::create_default();drawing.source_document_id=id;drawing.source_path=directory/"base.prtz";
    drawing.sheets.front().views.push_back(drawing::DrawingDocument::create_view(id,drawing.source_path,cache.back().mesh));
    const auto first_sheet=drawing.sheets.front().id;
    workspace::select_family_drawing_source(drawing,live,first_sheet,variant);
    require(drawing.sheets.front().selected_source_document_id==variant&&drawing.sheets.front().views.front().source_document_id==id&&
        drawing.source_path==directory/"base.prtz","Drawing sheet metadata variant changed its independent view source");
    drawing.save(directory/"long.drwz");const auto drw=drawing::DrawingDocument::load(directory/"long.drwz");
    require(drw.sheets.front().selected_source_document_id==variant,"Drawing sheet lost instance identity");
    auto parameters=workspace::user_parameters(live,variant);parameters.flat["name"]="Long renamed";parameters.values["name"][""]="Long renamed";
    const auto shape=live.open_part(variant)->session.calculated_boundaries().back().kernel_shape;
    static_cast<void>(workspace::set_user_parameters(live,variant,std::move(parameters)));
    require(workspace::family_table(live,id).instances.front().name=="Long renamed"&&live.open_part(variant)->session.document().name=="Long renamed","Instance rename did not update its stable row");
    require(live.open_part(variant)->session.calculated_boundaries().back().kernel_shape==shape,"Renaming a family member recalculated geometry");
    auto renamed_rows=workspace::family_table(live,id);const auto stable_row=renamed_rows.instances.front().id;
    renamed_rows.instances.front().name="Renamed in table";static_cast<void>(workspace::set_family_table(live,id,renamed_rows));
    require(live.open_part(variant)->session.document().name=="Renamed in table"&&live.open_part(variant)->session.document().family.row_id==stable_row&&
        live.open_part(variant)->session.calculated_boundaries().back().kernel_shape==shape,"Part table rename lost the open member identity or recalculated geometry");
    renamed_rows.instances.front().name="Long renamed";static_cast<void>(workspace::set_family_table(live,id,renamed_rows));
    require(workspace::open_family_instance(live,kernel,variant,"No cut")==no_cut,"Opening a sibling from an instance created a nested family");
    const auto rename_saved=workspace::prepare_document_save(live,id,directory/"base.prtz").write();require(workspace::complete_document_save(live,rename_saved),"Rename Save failed");
    const auto renamed=workspace::build_title_block_context_for_source(
        drw.sheets.front().selected_source_document_id,drw.source_path,nullptr);
    require(renamed.parameters.at("name")=="Long renamed"&&renamed.file_stem=="Long renamed","Closed Drawing did not resolve renamed instance from stable identity");
    require(workspace::read_drawing_source(nullptr,drw.source_path,drw.sheets.front().selected_source_document_id).first==variant,
        "Rename broke the saved Drawing sheet source");
    const auto member_files=live.save_copy(variant,directory/"renamed-copy.prtz");require(member_files.size()==1,"Instance Save As must create exactly one independent native file");
    auto root_copy=live.save_copy(id,directory/"family-copy.prtz");
    auto copied_family=document::PartDocument::load(directory/"family-copy.prtz");const auto copied_id=copied_family.document_id;
    live.add_part(std::move(copied_family),{},directory/"family-copy.prtz");
    const auto copied_variant=workspace::open_family_instance(live,kernel,copied_id,"Long renamed");
    require(copied_variant.starts_with(copied_id+":family:")&&!copied_variant.starts_with(id+":family:"),"Generic Save As retained old family ownership");
    static_cast<void>(workspace::close_document(live,copied_id,true));
    auto bad=table;bad.instances.push_back({"Invalid",{{length.name,"0"}}});static_cast<void>(workspace::set_family_table(live,id,bad));
    const auto count=live.size();bool rejected=false;try{workspace::open_family_instance(live,kernel,id,"Invalid");}catch(const std::exception&){rejected=true;}
    require(rejected&&live.size()==count&&std::abs(volume(kernel,live,id)-464)<1e-8,"Failed variant left a partial document or changed generic");
    bad=table;bad.bindings[length.name].owner_id="missing";rejected=false;try{static_cast<void>(workspace::set_family_table(live,id,bad));}catch(const std::exception&){rejected=true;}require(rejected,"Dangling family reference accepted");
    auto assembly=assembly::AssemblyDocument::create_default();assembly.name="Assembly";const auto aid=assembly.document_id;live.add_assembly(assembly,directory/"base.asmz");
    const auto component=live.insert_open_part(aid,id,"Block");
    document::FamilyTable assembly_table;assembly_table.columns={"Block"};assembly_table.bindings["Block"]={"component",component,{}};assembly_table.instances={{"Empty",{{"Block","no"}}}};
    static_cast<void>(workspace::set_family_table(live,aid,assembly_table));const auto av=workspace::open_family_instance(live,kernel,aid,"Empty");
    require(live.open_assembly(av)->session.document().find_occurrence(component)->suppressed&&!live.open_assembly(aid)->session.document().find_occurrence(component)->suppressed,"Family component presence mutated owning Assembly");
    auto* held_assembly=live.open_assembly(av);
    for(const auto& name:{"First Assembly rename","Second Assembly rename"}) {auto model=held_assembly->session.document();model.name=name;held_assembly->session.commit(std::move(model));}
    require(workspace::family_table(live,aid).instances.front().name=="Second Assembly rename","Repeated Assembly edits lost family ownership");
    auto assembly_rows=workspace::family_table(live,aid);const auto assembly_row=assembly_rows.instances.front().id;
    assembly_rows.instances.front().name="Assembly table rename";static_cast<void>(workspace::set_family_table(live,aid,assembly_rows));
    assembly_rows.instances.front().shared_name=false;assembly_rows.instances.front().labels={{"en","Assembly label"},{"cs","Sestava"}};
    static_cast<void>(workspace::set_family_table(live,aid,assembly_rows));
    require(live.open_assembly(aid)->session.undo()&&workspace::family_table(live,aid).instances.front().labels.empty(),"Assembly label Undo failed");
    require(live.open_assembly(aid)->session.redo()&&workspace::family_table(live,aid)==assembly_rows,"Assembly label Redo failed");
    require(live.open_assembly(av)->session.document().name=="Assembly table rename"&&live.open_assembly(av)->session.document().family.row_id==assembly_row,
        "Assembly table rename did not update the existing open member by stable row ID");
    auto changed_assembly=live.open_assembly(av)->session.document();changed_assembly.find_occurrence(component)->name="Shared component";
    live.open_assembly(av)->session.commit(std::move(changed_assembly));
    require(live.open_assembly(aid)->session.document().find_occurrence(component)->name=="Shared component","Assembly member edit did not propagate to parent");
    const auto assembly_saved=workspace::prepare_document_save(live,av,directory/"base.asmz").write();require(workspace::complete_document_save(live,assembly_saved),"Assembly member Save failed");
    const auto loaded_assembly=workspace::read_family_assembly(nullptr,directory/"base.asmz",av);
    require(document::parse_family_table(assembly::AssemblyDocument::load(directory/"base.asmz").family_table).instances.front().labels==assembly_rows.instances.front().labels,
        "Assembly labels did not survive save/reopen");
    require(loaded_assembly.family.parent_id==aid&&loaded_assembly.find_occurrence(component)->suppressed,"Single Assembly file lost evaluated variant");
    {
        auto parent=assembly::AssemblyDocument::create_default();
        const auto file=directory/"base.asmz",parent_file=directory/"hydrated-family-parent.asmz";
        const auto generic=assembly::AssemblyDocument::load(file);
        parent.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence("generic",aid,file,generic));
        parent.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence("member",av,file,loaded_assembly));
        parent.save(parent_file);
        workspace::Workspace cold;
        const auto parent_id=workspace::insert_native_document(cold,workspace::read_native_document(parent_file));
        const auto original=cold.open_assembly(parent_id)->session.document();
        cold.refresh_source_geometry();
        const auto& refreshed=cold.open_assembly(parent_id)->session.document();
        require(refreshed.components[0].calculated_source.shares_with(original.components[0].calculated_source)&&
                refreshed.components[1].calculated_source.shares_with(original.components[1].calculated_source)&&
                refreshed.components[0].source_document_id==aid&&refreshed.components[1].source_document_id==av&&
                !refreshed.components[0].nested_snapshot.front().manually_suppressed&&refreshed.components[1].nested_snapshot.front().manually_suppressed,
            "Native hydration mixed generic and evaluated Family sources or rebuilt unchanged packets");
        auto pending=workspace::read_native_document(parent_file);
        auto current=live;
        auto renamed_member=current.open_assembly(av)->session.document();renamed_member.name="Unsaved hydrated Family member";
        current.open_assembly(av)->session.commit(std::move(renamed_member));
        const auto current_parent=workspace::insert_native_document(current,std::move(pending));
        current.refresh_source_geometry();
        require(current.open_assembly(current_parent)->session.document().components[1].source_name=="Unsaved hydrated Family member",
            "Hydration overrode an open authoritative Family member");
    }
    auto assembly_member_drawing=drawing::DrawingDocument::create_default();
    assembly_member_drawing.source_document_id=av;assembly_member_drawing.source_path=directory/"base.asmz";
    const auto assembly_member_drawing_id=assembly_member_drawing.document_id;
    const auto verify_assembly_pair=[&](workspace::Workspace& owner,const fs::path& target) {
        require(owner.save_copy(assembly_member_drawing_id,target).size()==2,"Assembly Family Drawing did not produce a pair");
        auto model_path=target;model_path.replace_extension(".asmz");
        const auto model=assembly::AssemblyDocument::load(model_path);
        require(model.family.parent_id.empty()&&model.document_id!=av&&model.find_occurrence(component)->suppressed&&
            drawing::DrawingDocument::load(target).source_document_id==model.document_id,
            "Assembly Family Drawing copy lost its variant or retained family ownership");
    };
    live.add_drawing(assembly_member_drawing,directory/"assembly-member.drwz");
    verify_assembly_pair(live,directory/"open-assembly-member.drwz");
    workspace::Workspace cold_assembly_member;
    cold_assembly_member.add_drawing(assembly_member_drawing,directory/"assembly-member.drwz");
    verify_assembly_pair(cold_assembly_member,directory/"closed-assembly-member.drwz");
    require(live.remove(assembly_member_drawing_id),"Cannot retire the Assembly Family Drawing fixture");
    auto empty_drawing=drawing::DrawingDocument::create_default();
    empty_drawing.add_data_source({aid,directory/"base.asmz","Assembly"});
    workspace::select_family_drawing_source(empty_drawing,live,empty_drawing.sheets.front().id,av);
    require(empty_drawing.source_document_id==aid&&empty_drawing.sheets.front().selected_source_document_id==av,
        "Empty Drawing sheet cannot select an Assembly variant before view insertion");
    const auto generic_sheet=workspace::create_drawing_sheet(empty_drawing,workspace::SheetSettings{.name="Generic"});
    workspace::select_family_drawing_source(empty_drawing,live,generic_sheet,aid);
    require(empty_drawing.sheets.front().selected_source_document_id==av&&empty_drawing.sheets.front().bom_rows.empty()&&
        empty_drawing.find_sheet(generic_sheet)->selected_source_document_id==aid&&empty_drawing.find_sheet(generic_sheet)->bom_rows.empty(),
        "Drawing sheets did not retain independent Assembly variants and their actual BOM quantities");
    workspace::load_drawing_template(empty_drawing,empty_drawing.sheets.front().id,fs::absolute("tests/fixtures/drawing-library/ZE-TITLE-BLOCK-CS.tblz"),true,&live);
    workspace::load_drawing_template(empty_drawing,generic_sheet,fs::absolute("tests/fixtures/drawing-library/ZE-TITLE-BLOCK-CS.tblz"),true,&live);
    const auto variant_title=workspace::prepare_drawing_title_edit(
        empty_drawing,empty_drawing.sheets.front().id,&live,directory/"assembly.drwz");
    const auto generic_title=workspace::prepare_drawing_title_edit(
        empty_drawing,generic_sheet,&live,directory/"assembly.drwz");
    require(variant_title.source_document==av&&generic_title.source_document==aid,
        "Drawing title blocks did not follow their sheet variants");
    static_cast<void>(live.save_copy(av,directory/"assembly-copy.asmz"));require(assembly::AssemblyDocument::load(directory/"assembly-copy.asmz").family.parent_id.empty(),"Assembly Save As copy is still linked");
    live.display_top_level(id);live.activate(id);auto cwd=directory;command_host::Host host(live,kernel,cwd);
    auto query=host.execute({{"command","document.family.references"},{"arguments",{{"document",id}}}});require(query.ok&&!query.data.at("references").empty(),"CLI family reference catalog failed");
    auto opened=host.execute({{"command","document.family.open"},{"arguments",{{"document",id},{"instance","Long"}}}});if(!opened.ok)throw std::runtime_error(opened.code+": "+opened.message);require(opened.data.at("document")==variant,"CLI did not open the same family instance");
}
}
int main(){try{kernel::OcctKernel kernel;const auto root=fs::canonical(fs::temp_directory_path());const auto dir=root/("zima-family-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);mirror_family_test(kernel,dir);if(!std::getenv("ZIMA_VERIFY_MIRROR_FAMILY_MODEL")){catalogue_test(kernel,dir);retired_fastener_test(dir);fastener_family_test(kernel,dir);position_family_test(kernel,dir);mechanism_family_test(kernel,dir);fractional_family_test(kernel,dir);family_test(kernel,dir);component_test(kernel,dir);panel_hem_test(kernel,dir);bend_state_test(kernel,dir);unbend_family_draft_test(kernel,dir);std::cout<<"Linked Family Table, component insertion/replacement, cold nested sources, shared history, drawings and CLI passed\n";}require(dir.parent_path()==root,"Unsafe test cleanup");fs::remove_all(dir);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
