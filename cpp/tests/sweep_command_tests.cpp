#include <zima/workspace/sweep_point_operations.hpp>
#include "profile_command_fixture.hpp"
#include "sweep_test_support.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/sweep_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/placement_route.hpp>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <numbers>

using namespace zima;
using commands::Json;
namespace fs = std::filesystem;
namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void near(double value, double expected, double relative = 1e-8) {
    if (!std::isfinite(value) || std::abs(value - expected) > std::max(1e-5, std::abs(expected) * relative))
        throw std::runtime_error("Expected " + std::to_string(expected) + ", got " + std::to_string(value));
}
double measured_volume(const kernel::OcctKernel& kernel,kernel::BodyResult body) {
    kernel.ensure_body_properties(body);return body.volume;
}
struct Fixture {
    const kernel::OcctKernel& engine;
    workspace::Workspace live;
    command_host::Interaction interaction;
    fs::path directory;
    command_host::Host host;
    Fixture(const kernel::OcctKernel& kernel, const fs::path& directory)
        : engine(kernel), directory(directory), host(live, kernel, this->directory, options()) {}
    command_host::Options options() {
        command_host::Options value;
        value.settings = [] { return command_host::Settings{{fs::absolute("config/templates"), "START_PART_mm.prtz", "START_ASSEMBLY_mm.asmz", "Body"}, {}}; };
        value.interaction = [this] { return interaction; };
        return value;
    }
    Json run(const std::string& command, Json args = Json::object()) {
        const auto result = host.execute({{"command", command}, {"arguments", std::move(args)}});
        if (!result.ok) throw std::runtime_error(command + ": " + result.code + ": " + result.message);
        return result.data;
    }
    workspace::PartState& state() { return *live.open_part(live.active_document_id()); }
    double volume() { return measured_volume(engine,state().session.calculated_boundaries().back()); }
    void reject(const std::string& command, Json args, const char* code) {
        const auto before = state().session.document(); const auto revision = state().session.revision();
        const auto* cache = state().session.calculated_boundaries().data();
        const auto result = host.execute({{"command", command}, {"arguments", std::move(args)}});
        if (result.ok || result.code != code) throw std::runtime_error(command + " expected " + code + ", got " + result.code + ": " + result.message);
        require(state().session.revision() == revision && state().session.calculated_boundaries().data() == cache &&
            state().session.document().history == before.history && state().session.document().body_history == before.body_history && !host.change(),
            "Rejected Sweep command changed the document, history or calculated geometry");
    }
};
void verify_rounded_sweep_replay(const kernel::OcctKernel& kernel, const fs::path& directory, bool thin) {
    Fixture f(kernel,directory);
    const std::string name=thin?"rounded-thin":"rounded-solid";
    f.run("new",{{"type","part"},{"name",name}});
    auto feature=test_support::sweep_fixture(document::FeatureKind::Sweep3D);
    auto& sweep=feature.sweep3d;
    if(thin) {
        sweep.result_type=document::ProfileResultType::Thin;
        sweep.thin_mode=document::ThinMode::Symmetric;
        sweep.thickness=1;
    }
    auto& path=sweep.path;
    path.curve_rounding_enabled=true;
    auto point=document::create_owned_point(path.id);
    point.origin={15,0,10};
    point.curve_radius=5;
    path.curve_points.insert(path.curve_points.begin()+1,point);
    workspace::commit_sweep(f.live,kernel,f.live.active_document_id(),feature,workspace::SweepEditMode::Create);
    const auto file=directory/(name+".prtz");
    const auto replay=[&] {
        f.run("sweep3d.set",{{"container",feature.id},{"path",{{"points",Json::array({
            Json{{"construction",path.curve_points.front().id}},
            Json{{"construction",point.id},{"radius_mm",6}},
            Json{{"construction",path.curve_points.back().id}}
        })}}}});
        f.run("save");
        std::vector<kernel::BodyResult> bodies;
        const auto saved=document::PartDocument::load(file,&bodies);
        const auto& middle=saved.history.at(0).sweep3d.path.curve_points.at(1);
        require(middle.id==point.id&&middle.curve_radius==6&&!bodies.empty(),"Rounded Sweep lost its path point");
        // Trim both tangents by R tan(turn/2), then add the arc. The
        // symmetric annulus and solid disk both have area 4 pi.
        const double length=2*std::hypot(15.,10.)-2*6*1.5+2*6*std::atan(1.5);
        near(measured_volume(kernel,bodies.back()),4*std::numbers::pi*length,1e-5);
        std::ifstream input(file,std::ios::binary);
        require(input.good(),"Missing rounded Sweep file");
        return std::string(std::istreambuf_iterator<char>(input),{});
    };
    const auto cold=replay();
    f.run("undo");
    require(f.state().session.document().find_container(feature.id)->sweep3d.path.curve_points.at(1).curve_radius==5,
        "Rounded Sweep Undo did not restore the radius");
    require(replay()==cold,"Reference mesh reuse changed the rounded Sweep native file");
}
void verify_sweep_references(const kernel::OcctKernel& kernel,const fs::path& directory,document::FeatureKind kind) {
    const bool helical=kind==document::FeatureKind::HelicalSweep;
    const std::string prefix=helical?"helical":kind==document::FeatureKind::Sweep2D?"sweep2d":"sweep3d";
    const auto command=prefix+".reference.set",name=prefix+"-references";
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name",name}});
    auto definition=test_support::sweep_fixture(kind);const auto id=definition.id;
    // This contract compares mesh bounds at 1e-5 mm after rigid placement.
    // Keep its established calculation precision explicit, independently of
    // the new configurable approximation default used by creation tests.
    definition.sweep_precision.custom_tolerance=.001;
    const auto owner=f.live.active_document_id();
    workspace::commit_sweep(f.live,kernel,owner,definition,workspace::SweepEditMode::Create);
    {
    const auto revision=f.state().session.revision(),generation=f.state().session.data_generation();
    const auto* calculated=f.state().session.calculated_boundaries().data();
    const bool undo_before=f.state().session.can_undo(),redo_before=f.state().session.can_redo();
    for(int repeat=0;repeat<3;++repeat)workspace::commit_sweep(f.live,kernel,owner,
        *f.state().session.document().find_container(id),workspace::SweepEditMode::Replace);
    require(f.state().session.revision()==revision&&f.state().session.data_generation()==generation&&
        f.state().session.calculated_boundaries().data()==calculated&&
        f.state().session.can_undo()==undo_before&&f.state().session.can_redo()==redo_before,
        "Unchanged Sweep replaced calculated data or changed Undo/Redo");
    }
    const double volume=helical?std::numbers::pi*.25*std::hypot(4*std::numbers::pi*10,10):80*std::numbers::pi;
    const auto extent=[&] {
        const auto& vertices=f.state().session.calculated_boundaries().back().mesh.vertices;
        require(!vertices.empty(),"Sweep reference has no calculated mesh");
        const auto bounds=std::ranges::minmax_element(vertices,{},&kernel::Vec3::x);
        return std::pair{bounds.min->x,bounds.max->x};
    };
    const auto before_query=f.run(prefix+".get",{{"container",id}});
    Json request={{"container",id},{"index",0},{"reference",{{"owner",owner+":origin"},{"key","origin:plane:yz"}}},{"offset_mm",0}};
    require(f.run(command,request).at("changed")==true,"Sweep reference was not committed");
    const auto at_zero=extent();
    request["offset_mm"]=3;f.run(command,request);
    const auto shifted=extent();near(shifted.first-at_zero.first,3);near(shifted.second-at_zero.second,3);
    near(f.volume(),volume,helical?1e-3:1e-8);
    const auto assigned=*f.state().session.document().find_container(id);
    const auto after_query=f.run(prefix+".get",{{"container",id}});
    for(const auto* key:helical?std::vector<const char*>{"sketches","circle","start_point","guide_start_point"}:
            std::vector<const char*>{"profiles",kind==document::FeatureKind::Sweep2D?"path_sketch":"path"})
        require(after_query.at(key)==before_query.at(key),"Sweep reference replaced an original path or profile identity");
    require(assigned.id==definition.id&&assigned.feature_id==definition.feature_id&&
        assigned.container_origin==definition.container_origin,"Reference input replaced the Sweep identity");
    const auto revision=f.state().session.revision();const auto* cache=f.state().session.calculated_boundaries().data();
    require(f.run(command,request).at("changed")==false&&f.state().session.revision()==revision&&
        f.state().session.calculated_boundaries().data()==cache&&!f.host.change(),"Repeated Sweep reference calculated or added history");
    f.run("undo");near(extent().first,at_zero.first);
    {
        const auto before_noop=f.state().session.revision();
        require(f.state().session.can_redo(),"Sweep fixture has no Redo branch");
        workspace::commit_sweep(f.live,kernel,owner,*f.state().session.document().find_container(id),workspace::SweepEditMode::Replace);
        require(f.state().session.revision()==before_noop&&f.state().session.can_redo(),"Unchanged Sweep discarded Redo");
    }
    f.run("redo");require(*f.state().session.document().find_container(id)==assigned,"Sweep reference Redo lost its owned data");
    auto bad=request;bad["reference"]["owner"]="missing";f.reject(command,bad,"reference_not_available");
    bad=request;bad["reference"]={{"owner",definition.container_origin.id},{"key","origin:point"}};
    f.reject(command,bad,"reference_not_available");
    bad=request;bad["reference"]["instance_path"]="not-local";f.reject(command,bad,"invalid_arguments");
    bad=request;bad["index"]=1;f.reject(command,bad,"duplicate_reference");
    bad=request;bad["index"]=4294967296LL;f.reject(command,bad,"invalid_arguments");
    f.reject(helical?"sweep2d.reference.set":"helical.reference.set",request,"wrong_feature");
    f.interaction.editing=true;f.reject(command,request,"editing_in_progress");f.interaction={};
    auto generic=request;generic.erase("container");generic["object"]=id;generic["offset_mm"]=5;
    require(f.run("placement.reference.set",generic).at("placement").at("x")==5,"Generic Sweep reference returned incorrect placement");
    near(extent().first-shifted.first,2);f.run("undo");near(extent().first,shifted.first);
    auto locked=assigned;locked.placement.references.front().offset_locked=true;
    workspace::commit_sweep(f.live,kernel,owner,locked,workspace::SweepEditMode::Replace);
    request["offset_mm"]=99;f.run(command,request);near(extent().first,shifted.first);
    require(f.state().session.document().find_container(id)->placement.references.front().offset_locked,"Sweep reference removed its distance lock");
    f.run("save");std::vector<kernel::BodyResult> saved_cache;
    const auto saved=document::PartDocument::load(directory/(name+".prtz"),&saved_cache);
    require(saved.history==f.state().session.document().history&&!saved_cache.empty(),"Native Sweep lost original references or owned profiles");
    near(measured_volume(kernel,saved_cache.back()),volume,helical?1e-3:1e-8);
    const auto body=saved.body_history.active_body_id();f.run("body.create",{{"name","Inactive reference test"}});
    f.reject(command,request,"inactive_body");f.run("body.activate",{{"body",body}});
}
void verify_sweep_commands(const kernel::OcctKernel& kernel, const fs::path& directory, document::FeatureKind kind) {
    const bool helical = kind == document::FeatureKind::HelicalSweep;
    const std::string prefix = helical ? "helical" : kind == document::FeatureKind::Sweep2D ? "sweep2d" : "sweep3d";
    std::cout<<"Sweep command fixture: "<<prefix<<std::endl;
    Fixture f(kernel, directory);
    const auto missing = f.host.execute({{"command", prefix + ".get"}, {"arguments", {{"container", "absent"}}}});
    require(missing.code == "unsupported_document", "Sweep query without a Part was not rejected");
    f.run("new", {{"type", "part"}, {"name", prefix}});
    const auto definition = test_support::sweep_fixture(kind); const auto id = definition.id;
    workspace::commit_sweep(f.live, kernel, f.live.active_document_id(), definition, workspace::SweepEditMode::Create);
    const auto body = f.state().session.document().body_history.active_body_id();
    const auto helix_volume = [](double pitch) { return std::numbers::pi * .25 * std::hypot(2 * std::numbers::pi * 10 * 10 / pitch, 10); };
    const double initial = helical ? helix_volume(5) : 80 * std::numbers::pi;
    near(f.volume(), initial, helical ? 1e-3 : 1e-8);
    const auto revision = f.state().session.revision(); const auto* cache = f.state().session.calculated_boundaries().data();
    const auto get = f.run(prefix + ".get", {{"container", id}});
    require(get.at("feature") == definition.feature_id && get.at("body") == body &&
        f.state().session.revision() == revision && f.state().session.calculated_boundaries().data() == cache && !f.host.change(), "Sweep query changed calculated data or lost ownership");
    require(get.at("precision_mm")==definition.sweep_precision.effective()&&!get.at("custom_precision").get<bool>(),
        "Sweep query lost its default precision");
    if(kind==document::FeatureKind::Sweep2D) {
        const auto profile=definition.sweep2d.profiles.front().id;
        const auto start=get.at("stations").front().at("point"),end=get.at("stations").back().at("point");
        for(unsigned flip=0;flip<4;++flip) {
            const bool reversed=flip%2==0;
            const auto changed=f.run("sweep2d.set",{{"container",id},{"path_reversed",reversed},
                {"profiles",Json::array({{{"profile",profile}}})}});
            require(changed.at("path_reversed")==reversed&&changed.at("stations").front().at("point")==
                (reversed?end:start),"Combined direction/profile edit lost its start");
            near(f.volume(),initial,1e-8);
            f.run("undo");require(f.run("sweep2d.get",{{"container",id}}).at("path_reversed")!=reversed,
                "Direction Undo failed");
            f.run("redo");require(f.run("sweep2d.get",{{"container",id}}).at("path_reversed")==reversed,
                "Direction Redo failed");
        }
    }
    f.reject(prefix+".set",{{"container",id},{"precision_mm",0}},"sweep_rejected");
    const auto precision=f.run(prefix+".set",{{"container",id},{"precision_mm",.05}});
    require(precision.at("precision_mm")==.05&&precision.at("custom_precision").get<bool>(),"Custom sweep precision not committed");
    f.run("undo");require(!f.state().session.document().find_container(id)->sweep_precision.custom_tolerance,"Undo lost default precision");
    f.run("redo");require(f.state().session.document().find_container(id)->sweep_precision.custom_tolerance==.05,"Redo lost custom precision");
    const auto precision_file=directory/(prefix+"-precision.prtz");
    f.state().session.document().save(precision_file,f.state().session.calculated_boundaries());
    auto precise_saved=document::PartDocument::load(precision_file);
    precise_saved.document_precision["linear_tolerance"]="0.0001";
    const auto saved_request=precise_saved.kernel_operations();
    require(std::get<kernel::Sweep3DRequest>(saved_request.back().primitive).linear_tolerance==.05 &&
        saved_request.back().boolean_tolerance==.0001,"Saved feature precision changed with document Boolean tolerance");
    f.run(prefix+".set",{{"container",id},{"custom_precision",false}});
    require(!f.state().session.document().find_container(id)->sweep_precision.custom_tolerance,"Cannot restore saved sweep default");
    const auto surface=f.run(prefix+".set",{{"container",id},{"result_type","surface"}});
    require(surface.at("result_type")=="surface","Surface mode missing from command result");near(f.volume(),0);
    f.reject(prefix+".set",{{"container",id},{"combine","subtract"}},"invalid_arguments");
    f.run("undo");near(f.volume(),initial,helical?1e-3:1e-8);
    f.run("redo");near(f.volume(),0);f.run("undo");
    if(helical) {
        const auto thin=f.run(prefix+".set",{{"container",id},{"result_type","thin"},{"thickness_mm",.1},{"thin_mode","symmetric"},{"precision_mm",.001}});
        require(thin.at("result_type")=="thin"&&thin.at("thickness_mm")==.1,"Helical Thin parameters missing from command result");
        near(f.volume(),initial*.4,1e-3);
        f.run("value_lock.set",{{"object",id},{"key","thickness"},{"locked",true}});
        f.reject(prefix+".set",{{"container",id},{"thickness_mm",.2}},"value_locked");
        f.run("undo");f.run("undo");
    }
    const auto field = helical ? "pitch_mm" : "thickness_mm";
    Json patch = {{"container", id}, {field, helical ? 10.0 : .5}, {"name", "Upravené tažení"}};
    if (helical) patch["left_handed"] = true;
    else { patch["result_type"] = "thin"; patch["thin_mode"] = "symmetric"; }
    f.run(prefix + ".set", patch);
    const double changed = helical ? helix_volume(10) : 40 * std::numbers::pi;
    near(f.volume(), changed, helical ? 1e-3 : 1e-8);
    f.run("undo"); near(f.volume(), initial, helical ? 1e-3 : 1e-8);
    f.run("redo"); near(f.volume(), changed, helical ? 1e-3 : 1e-8);
    f.run(prefix + ".set", {{"container", id}, {"placement", {{"x", 7}, {"rotation_y", 30}}}});
    near(f.volume(), changed, helical ? 1e-3 : 1e-8);
    f.reject(prefix + ".set", {{"container", id}, {field, 0}, {"name", "Invalid"}}, "invalid_arguments");
    f.reject(prefix + ".set", {{"container", id}, {field, true}}, "invalid_arguments");
    f.reject(prefix + ".set", {{"container", id}, {"combine", "invalid"}}, "invalid_arguments");
    f.reject(prefix + ".set", {{"container", id}, {"placement", {{"unknown", 1}}}}, "parameter_not_editable");
    if (helical) f.reject(prefix + ".set", {{"container", id}, {"circle", "missing"}}, "sweep_rejected");
    f.interaction.editing = true;
    f.reject(prefix + ".set", {{"container", id}, {field, 2}}, "editing_in_progress");
    f.run(prefix + ".get", {{"container", id}}); f.interaction = {};
    auto locked = f.state().session.document(); locked.find_container(id)->value_locks.insert(helical ? "pitch" : "thickness");
    f.state().session.commit(std::move(locked), f.state().session.calculated_boundaries());
    f.reject(prefix + ".set", {{"container", id}, {field, 2}}, "value_locked");
    f.run("save"); std::vector<kernel::BodyResult> reopened;
    const auto saved = document::PartDocument::load(directory / (prefix + ".prtz"), &reopened);
    require(saved.history == f.state().session.document().history,
        "Sweep native persistence lost parameters or embedded profile identity");
    auto cold = saved;
    const auto recalculated = workspace::calculate_part_with_resolved_references(kernel, cold);
    require(cold.history == saved.history, "Cold calculation changed persisted Sweep frames or identities");
    near(measured_volume(kernel,recalculated.back()), changed, helical ? 1e-3 : 1e-8);
    near(measured_volume(kernel,reopened.back()), changed, helical ? 1e-3 : 1e-8);
    f.run("body.create", {{"name", "Other"}});
    f.reject(prefix + ".set", {{"container", id}, {"name", "Inactive"}}, "inactive_body");
    f.run("body.activate", {{"body", body}});
    if (kind == document::FeatureKind::Sweep3D) {
        const auto path_id = definition.sweep3d.path.id;
        const auto first = definition.sweep3d.path.curve_points.front().id;
        const auto last = definition.sweep3d.path.curve_points.back().id;
        const auto path = f.run("construction.get", {{"construction", path_id}});
        require(path.at("owning_feature") == id && path.at("coordinate_system") == "container" &&
            path.at("coordinate_owner") == id && path.at("body") == body && path.at("children").size() == 2,
            "Embedded path query lost its feature, frame or Body");
        const auto points = f.run("construction.list", {{"parent", path_id}});
        require(points.at("total") == 2 && points.at("items")[0].at("owning_feature") == id,
            "Embedded path child query lost ownership");
        require(f.run(prefix + ".get", {{"container", id}}).at("stations").size() == 2,
            "Sweep query omitted stable path stations");
        f.reject("construction.set", {{"construction", first}, {"values", {{"z", 1}}}}, "embedded_construction");
        const auto update = [&](Json value) { f.run("sweep3d.set", {{"container", id}, {"path", std::move(value)}}); };
        const auto entry = [](const std::string& point, Json fields = Json::object()) {
            fields["construction"] = point; return fields;
        };
        const auto reject_path = [&](Json path, const char* code) {
            f.reject("sweep3d.set", {{"container", id}, {"path", std::move(path)}}, code);
        };
        update({{"points", Json::array({entry(first), entry(last, {{"values", {{"z", 30}}}})})}});
        near(f.volume(), 60 * std::numbers::pi);
        f.run("undo"); near(f.volume(), changed);
        f.run("redo"); near(f.volume(), 60 * std::numbers::pi);
        update({{"curve_type", "interpolating_spline"}, {"points", Json::array({entry(first),
            Json{{"values", {{"z", 15}}}}, entry(last)})}});
        near(f.volume(), 60 * std::numbers::pi);
        const auto spline = f.run("construction.get", {{"construction", path_id}});
        const auto middle = spline.at("children")[1].get<std::string>();
        require(spline.at("curve_type") == "interpolating_spline" &&
            spline.at("children")[0] == first && spline.at("children")[2] == last,
            "Path insertion changed surviving point identities");
        update({{"curve_type", "polyline"}, {"rounding_enabled", true}, {"points", Json::array({entry(first),
            entry(middle, {{"values", {{"z", 20}}}, {"radius_mm", 5}}),
            entry(last, {{"values", {{"x", 10}, {"z", 20}}}})})}});
        const double rounded_volume = 2 * std::numbers::pi * (20 + 2.5 * std::numbers::pi);
        near(f.volume(), rounded_volume, 1e-6);
        const auto rounded = f.run(prefix + ".get", {{"container", id}});
        require(rounded.at("stations_valid") == true && rounded.at("stations").size() == 4 &&
            rounded.at("stations")[1].at("incoming") == true && rounded.at("stations")[2].at("point") == middle,
            "Rounded path stations did not distinguish incoming and outgoing branches");
        reject_path({{"points", Json::array({entry(first), entry(first)})}}, "invalid_arguments");
        reject_path({{"points", Json::array({entry(first), entry("foreign")})}}, "construction_not_found");
        reject_path({{"rounding_enabled", 1}}, "invalid_arguments");
        reject_path({{"origin_mm", {1, 2, 3}}}, "invalid_arguments");
        reject_path({{"points", Json::array({entry(middle), entry(last)})}}, "sweep_rejected");
        auto referenced = f.state().session.document();
        auto moved_body = *referenced.body_history.find(body);
        moved_body.scope.placement.references.clear();
        moved_body.scope.placement.x = 100;
        moved_body.scope.placement.rotation_z = 40;
        moved_body.scope.placement.absolute_rotation_z = 40;
        referenced.body_history.update_body(std::move(moved_body));
        auto& point = referenced.find_container(id)->sweep3d.path.curve_points.front();
        point.references.push_back({{}, definition.sweep3d.path.container_origin.id, "origin:plane:xy", 0, true});
        referenced.resolve_constructions();
        auto moved_geometry = workspace::calculate_part_with_resolved_references(kernel, referenced);
        f.state().session.commit(std::move(referenced), std::move(moved_geometry));
        near(f.volume(), rounded_volume, 1e-6);
        reject_path({{"points", Json::array({entry(first, {{"values", {{"z", 1}}}}),
            entry(middle), entry(last)})}}, "parameter_not_editable");
        update({{"points", Json::array({entry(first, {{"values", {{"x", 0}}}}), entry(middle), entry(last)})}});
        near(f.volume(), rounded_volume, 1e-6);
        f.run("save");
        const auto path_saved = document::PartDocument::load(directory / (prefix + ".prtz"));
        require(path_saved.history == f.state().session.document().history,
            "Embedded path save lost points, native references or profile frames");
        auto broken = f.state().session.document();
        auto& broken_points = broken.find_container(id)->sweep3d.path.curve_points;
        broken_points[1].origin = broken_points[0].origin;
        f.state().session.commit(std::move(broken), f.state().session.calculated_boundaries());
        const auto broken_revision = f.state().session.revision();
        const auto* broken_cache = f.state().session.calculated_boundaries().data();
        const auto inspected = f.run("sweep3d.get", {{"container", id}});
        require(inspected.at("stations_valid") == false && inspected.contains("stations_error") &&
            f.state().session.revision() == broken_revision && f.state().session.calculated_boundaries().data() == broken_cache,
            "Reading an invalid route changed the Part or hid its editable parameters");
        f.run("undo");
    }
}
std::string add_route_point(Fixture& f, const kernel::OcctKernel& kernel,
        const std::string& route_owner, const document::ConstructionReference& anchor,
        double distance,const std::string& route_key="placement-route:3d") {
    auto next=f.state().session.document();
    auto sketch=sketcher::Sketch::create_default();
    auto point=document::PartDocument::create_feature_container(sketch.id);
    sketch.owner_container_id=point.id;next.sketches.push_back(std::move(sketch));
    point.feature.type=document::FeatureType::Point;
    point.placement.references={document::ConstructionReference{{},route_owner,route_key},anchor};
    point.placement.references.back().station_mode=document::PlacementStationMode::Distance;
    point.placement.references.back().supports_offset=true;
    point.placement.references.back().offset=distance;
    const auto id=point.id;
    next.insert_history_entry(document::PartHistoryKind::Feature,id);next.history.push_back(point);
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,next,&f.state().session.calculated_boundaries());
    if(!next.find_container(id)->placement.reference_valid) {
        for(const auto& [owner,error]:next.reference_errors)std::cerr<<owner<<": "<<error<<'\n';
        throw std::runtime_error("Route Point fixture did not resolve: "+route_owner+" / "+route_key);
    }
    f.state().session.commit(std::move(next),std::move(calculated));return id;
}
void verify_trajectory_conversion(const kernel::OcctKernel& kernel, const fs::path& directory) {
    std::cout<<"Whole-route 3D conversion fixture\n"<<std::flush;
    Fixture f(kernel, directory);
    f.run("new", {{"type","part"},{"name","trajectory-conversion"}});
    const auto response = f.run("construction.create", {{"kind","curve3d"},{"name","Trajectory"},
        {"values",{{"x",7},{"y",-3},{"z",8},{"rotation_y",30}}},
        {"points",Json::array({Json{{"values",{{"z",0}}}},Json{{"values",{{"z",20}}}}})}});
    const auto path_id = response.at("construction").get<std::string>();
    const auto id = f.live.active_document_id();
    auto& session = f.state().session;
    const auto original = *session.document().find_construction(path_id);
    const auto consumer_id = f.run("construction.create", {{"kind","point"},{"name","Path consumer"}})
        .at("construction").get<std::string>();
    f.run("construction.reference.set", {{"construction",consumer_id},{"index",0},
        {"reference",{{"owner",original.curve_points.back().container_origin.id},{"key","point"}}}});
    const auto consumer = *session.document().find_construction(consumer_id);
    const auto route_point=add_route_point(f,kernel,original.entity_id,
        {{},original.curve_points.front().container_origin.id,"point"},7.);
    std::cout<<"  Station created\n"<<std::flush;
    const auto station=session.document().find_container(route_point)->placement;
    near(station.x,10.5);near(station.y,-3.);near(station.z,8.+7.*std::cos(std::numbers::pi/6.));
    const auto check_consumer = [&](const char* stage) {
        const auto& placed=session.document().find_container(route_point)->placement;
        require(placed.reference_valid&&placed.references==station.references,"Conversion broke whole-route Point reference identity");
        near(placed.x,station.x);near(placed.y,station.y);near(placed.z,station.z);
        const auto* value = session.document().find_construction(consumer_id);
        if (!value || !value->reference_valid || value->references!=consumer.references ||
            std::hypot(value->origin.x-consumer.origin.x,value->origin.y-consumer.origin.y,
                       value->origin.z-consumer.origin.z)>=1e-8) {
            std::cerr << stage << ": original " << consumer.origin.x << ',' << consumer.origin.y << ',' << consumer.origin.z;
            if (value) std::cerr << " current " << value->origin.x << ',' << value->origin.y << ',' << value->origin.z
                << " valid " << value->reference_valid << " refs " << value->references.size();
            throw std::runtime_error("Conversion broke a reference to a retained trajectory point");
        }
    };
    const auto initial_order = session.document().history_order;
    auto sweep = test_support::sweep_fixture(document::FeatureKind::Sweep3D);
    sweep.placement = workspace::read_placement(f.live,id,path_id).placement;
    document::PartDocument::set_sweep3d_owned_path(sweep, original);
    sweep.sweep3d.profiles.front().point_id = original.curve_points.front().id;
    require(document::PartDocument::reframe_sweep3d_profile(sweep,0),"Cannot frame conversion profile");
    const auto sweep_id = sweep.id;
    const auto revision = session.revision();
    workspace::convert_curve_to_sweep(f.live,kernel,id,std::move(sweep));
    std::cout<<"  Converted to Sweep\n"<<std::flush;
    static_cast<void>(workspace::materialize_part_history_input_boundary(f.live,kernel,id,route_point));
    const auto input=session.rollback_boundary(route_point);
    require(input&&input->input_body&&!input->input_body->mesh.triangles.empty(),
        "Point Properties input lost the preceding converted Sweep solid");
    auto context=session.document().body_history;
    const auto boundary=context.rollback_before(route_point);
    context.activate(boundary.body_id);
    context.set_history_cursor(boundary.body_id,boundary.entry_count);
    require(!session.body_context_mesh(&context).triangles.empty(),
        "Point Properties Body context hid the preceding converted Sweep solid");
    const auto& converted = session.document();
    require(session.revision()==revision+1 && converted.history_order.size()==initial_order.size() &&
                !converted.find_construction(path_id) && converted.find_container(sweep_id),
        "Curve conversion did not replace exactly one item in a single transaction");
    require(converted.find_container(sweep_id)->sweep3d.path.curve_points==original.curve_points,
        "Curve conversion replaced its native point definitions");
    check_consumer("curve to sweep");
    require(!kernel::placement_route_pieces(workspace::part_construction_dimension_geometry(converted,session.calculated_boundaries()).edges,
        original.entity_id,"placement-route:3d",{}).empty(),"Sweep axis does not offer its original route to Point reference entry");
    if(const auto* output=std::getenv("ZIMA_VERIFY_ROUTE_FIXTURES"))
        converted.save(fs::path(output)/"curve-sweep.prtz",session.calculated_boundaries());
    near(f.volume(),80*std::numbers::pi);
    workspace::convert_sweep_to_curve(f.live,kernel,id,sweep_id,original);
    std::cout<<"  Converted to Curve\n"<<std::flush;
    require(session.revision()==revision+2 && session.document().history_order==initial_order &&
                !session.document().find_container(sweep_id) && session.document().find_construction(path_id),
        "Sweep conversion did not restore the standalone path at its original history position");
    check_consumer("sweep to curve");
    f.run("undo");
    check_consumer("undo");
    std::cout<<"  Undo checked\n"<<std::flush;
    require(session.document().find_container(sweep_id)!=nullptr,"Undo did not restore the Sweep and its profiles");
    near(f.volume(),80*std::numbers::pi);
    f.run("redo");
    check_consumer("redo");
    std::cout<<"  Redo checked\n"<<std::flush;
    f.run("save");
    std::cout<<"  Saved\n"<<std::flush;
    const auto reopened=document::PartDocument::load(directory/"trajectory-conversion.prtz");
    require(reopened.find_container(route_point)->placement==session.document().find_container(route_point)->placement,
        "Converted whole-route Point changed after native reopen");
    require(reopened.find_construction(path_id) && reopened.find_construction(path_id)->curve_points==original.curve_points &&
                !reopened.find_container(sweep_id),
        "The saved converted path lost native points or retained the Sweep");
}
void verify_planar_point_route(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","planar-route-point"}});
    auto sweep=test_support::sweep_fixture(document::FeatureKind::Sweep2D);
    auto path=sketcher::Sketch::from_serialized(sweep.sweep2d.path_sketch);
    static_cast<void>(path.add_segment(0,20,0,40));sweep.sweep2d.path_sketch=path.serialized();
    const auto owner=f.live.active_document_id();
    workspace::commit_sweep(f.live,kernel,owner,sweep,workspace::SweepEditMode::Create);
    const auto route_key="placement-route:segment:"+path.segments.front().id;
    document::ConstructionReference anchor{{},path.id,"point:"+path.segments.front().first_point_id,0.,true};
    const auto point=add_route_point(f,kernel,path.id,anchor,23.,route_key);
    auto& session=f.state().session;
    require(session.document().find_container(point)->placement.reference_valid,"2D Sweep whole-route Point is unresolved");
    const auto geometry=session.document().sketch_placement_reference_geometry(point);
    require(std::ranges::any_of(geometry.edges,[&](const auto& edge){return edge.reference.owner_id==path.id&&edge.display_owner_id==sweep.id;}),
        "2D Sweep axis has no authored path association");
    require(kernel::placement_route_pieces(geometry.edges,path.id,route_key,{}).size()==2,"2D Sweep whole route omits a segment");
    static_cast<void>(workspace::materialize_part_history_input_boundary(f.live,kernel,owner,point));
    const auto boundary=session.rollback_boundary(point);
    require(boundary&&boundary->input_body&&!boundary->input_body->mesh.triangles.empty(),"2D Sweep Point Properties hid its source solid");
    if(const auto* output=std::getenv("ZIMA_VERIFY_ROUTE_FIXTURES"))session.document().save(fs::path(output)/"planar-sweep.prtz",session.calculated_boundaries());
    std::cout<<"2D Sweep multi-segment route Point, source ownership and rollback solid passed\n";
}
void verify_helical_curve_conversion(const kernel::OcctKernel& kernel, const fs::path& directory) {
    std::cout<<"Whole-route Helical conversion fixture\n"<<std::flush;
    Fixture f(kernel,directory);
    f.run("new",{{"type","part"},{"name","helical-curve-conversion"}});
    auto feature=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
    const auto section=feature.helical.sketches[2];
    feature.helical.curve_only=true;
    const auto id=f.live.active_document_id(), owner=feature.id;
    workspace::commit_sweep(f.live,kernel,id,feature,workspace::SweepEditMode::Create);
    auto& session=f.state().session;
    const auto path=[&] {return document::PartDocument::helical_curve_geometry(
        *session.document().find_container(owner));};
    const auto refs=path().original_references.edges;
    const auto endpoints=path().original_references.points;
    require(endpoints.size()==4&&path().points.size()==4&&path().axes.size()==1,
        "Helical Curve path and rotation-axis endpoints are not offered");
    std::vector<std::string> attached;
    for(const auto& endpoint:endpoints) {
        auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
        point.references={{{},endpoint.reference.owner_id,endpoint.reference.semantic_key}};
        attached.push_back(point.id);
        workspace::commit_construction(f.live,id,point,workspace::ConstructionEditMode::Create);
    }
    const auto check_endpoints=[&](const auto& part) {
        const auto current=document::PartDocument::helical_curve_geometry(*part.find_container(owner));
        require(current.original_references.points.size()==4,"Helical endpoint references disappeared");
        for(std::size_t i=0;i<endpoints.size();++i) {
            const auto& endpoint=current.original_references.points[i];
            require(endpoint.reference==endpoints[i].reference,"Helical endpoint identity changed");
            const auto* point=part.find_construction(attached[i]);
            require(point&&point->reference_valid,"Dependent endpoint Point became unresolved");
            near(point->origin.x,endpoint.position.x);near(point->origin.y,endpoint.position.y);near(point->origin.z,endpoint.position.z);
        }
    };
    check_endpoints(session.document());
    auto anchor=document::PartDocument::create_construction(document::ConstructionKind::Point);
    anchor.origin=refs.front().points.front();const auto anchor_origin=anchor.container_origin.id;
    workspace::commit_construction(f.live,id,anchor,workspace::ConstructionEditMode::Create);
    const auto route_point=add_route_point(f,kernel,owner,{{},anchor_origin,"point"},12.);
    const auto station=session.document().find_container(route_point)->placement;
    const auto check_point=[&](const auto& part) {
        check_endpoints(part);
        const auto& p=part.find_container(route_point)->placement;
        require(p.reference_valid&&p.references==station.references,"Helical conversion broke the route Point reference");
        near(p.x,station.x);near(p.y,station.y);near(p.z,station.z);
    };
    const auto same_path=[&](const auto& edges) {
        return std::ranges::equal(edges,refs,[](const auto& a,const auto& b) {
            return a.reference==b.reference && a.points==b.points && a.exact_spline==b.exact_spline;
        });
    };
    require(!refs.empty() && !path().edges.empty() && !session.calculated_boundaries().back().has_solid(),
        "Helical Curve did not publish its path independently of material");
    auto sweep=*session.document().find_container(owner);
    sweep.helical.curve_only=false;
    sweep.helical.sketches[2]=section;
    workspace::commit_sweep(f.live,kernel,id,sweep,workspace::SweepEditMode::Replace);
    check_point(session.document());
    if(const auto* output=std::getenv("ZIMA_VERIFY_ROUTE_FIXTURES"))
        session.document().save(fs::path(output)/"helical-sweep.prtz",session.calculated_boundaries());
    require(session.calculated_boundaries().back().has_solid() &&
        same_path(path().original_references.edges),
        "Helical Sweep changed the curve or failed to add material");
    for(const auto& endpoint:endpoints)require(std::ranges::any_of(session.calculated_boundaries().back().mesh.points,
        [&](const auto& point){return point.reference==endpoint.reference;}),"Sweep centerline replaced a Curve endpoint identity");
    auto curve=*session.document().find_container(owner);
    curve.helical.curve_only=true;
    workspace::commit_sweep(f.live,kernel,id,curve,workspace::SweepEditMode::Replace);
    const auto check=[&](const auto& part) {
        check_point(part);
        const auto* current=part.find_container(owner);
        const auto profile=sketcher::Sketch::from_serialized(current->helical.sketches[2]);
        require(current->helical.curve_only && profile.points.empty() &&
                same_path(document::PartDocument::helical_curve_geometry(*current).original_references.edges),
            "Helical mode conversion retained the profile or changed the owned path");
    };
    check(session.document());
    f.run("undo");
    check_point(session.document());
    require(!session.document().find_container(owner)->helical.curve_only &&
            session.calculated_boundaries().back().has_solid(),
            "Undo did not restore the Helical Sweep and its profile");
    f.run("redo");
    check(session.document());
    f.run("save");
    check(document::PartDocument::load(directory/"helical-curve-conversion.prtz"));
    for(double pitch:{7.,3.,6.}) {
        auto changed=*session.document().find_container(owner);changed.helical.pitch=pitch;
        changed.helical.left_handed=!changed.helical.left_handed;
        auto guide=sketcher::Sketch::from_serialized(changed.helical.sketches[1]);
        for(auto& point:guide.points)if(point.id!=changed.helical.guide_start_point_id)point.y+=1.;
        changed.helical.sketches[1]=guide.serialized();
        workspace::commit_sweep(f.live,kernel,id,changed,workspace::SweepEditMode::Replace);
        check_endpoints(session.document());
        f.run("undo");check_endpoints(session.document());f.run("redo");check_endpoints(session.document());
        f.run("save");check_endpoints(document::PartDocument::load(directory/"helical-curve-conversion.prtz"));
    }
}

void verify_helical_endpoint_with_cap(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory);
    f.run("new",{{"type","part"},{"name","helical-endpoint-with-cap"}});
    const auto source=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
    const auto document_id=f.live.active_document_id();
    workspace::commit_sweep(f.live,kernel,document_id,source,workspace::SweepEditMode::Create);
    auto& session=f.state().session;
    const auto path=document::PartDocument::helical_curve_geometry(*session.document().find_container(source.id));
    const auto endpoint=std::ranges::find_if(path.original_references.points,[](const auto& p){return p.reference.semantic_key.starts_with("sweep:path-point:end:");});
    require(endpoint!=path.original_references.points.end(),"Helical end Point is missing");
    const auto& faces=session.calculated_boundaries().back().mesh.original_references.triangle_references;
    const auto cap=std::ranges::find_if(faces,[&](const auto& face){return face.owner_id==source.id&&face.semantic_key.starts_with("end:from:");});
    require(cap!=faces.end(),"Helical end cap is missing");
    auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
    point.references={{{},source.id,endpoint->reference.semantic_key},{{},source.id,cap->semantic_key}};
    auto& direction=point.references.back();direction.orientation_only=true;
    direction.orientation_drives_rotation=true;direction.orientation_role="direction";
    const auto point_id=point.id;
    workspace::commit_construction(f.live,document_id,point,workspace::ConstructionEditMode::Create);
    const auto references=session.document().find_construction(point_id)->references;
    const auto check=[&](const document::PartDocument& part) {
        const auto geometry=document::PartDocument::helical_curve_geometry(*part.find_container(source.id));
        const auto current=std::ranges::find_if(geometry.original_references.points,[&](const auto& p){return p.reference==endpoint->reference;});
        const auto* attached=part.find_construction(point_id);
        require(attached&&attached->reference_valid&&attached->references==references,
            "Exact cap selection masked the authored Helical endpoint");
        require(current!=geometry.original_references.points.end(),"Helical endpoint identity changed");
        near(attached->origin.x,current->position.x);near(attached->origin.y,current->position.y);near(attached->origin.z,current->position.z);
    };
    check(session.document());
    for(double pitch:{7.,3.,6.}) {
        auto changed=*session.document().find_container(source.id);changed.helical.pitch=pitch;
        changed.helical.left_handed=!changed.helical.left_handed;
        workspace::commit_sweep(f.live,kernel,document_id,changed,workspace::SweepEditMode::Replace);
        check(session.document());f.run("undo");check(session.document());f.run("redo");check(session.document());
        f.run("save");check(document::PartDocument::load(directory/"helical-endpoint-with-cap.prtz"));
    }
}

void verify_release_trajectory_points(const kernel::OcctKernel& kernel, const fs::path& directory) {
    for (const bool as_sweep : {false, true}) {
        Fixture f(kernel, directory);
        const std::string name = as_sweep ? "release-sweep-points" : "release-curve-points";
        f.run("new", {{"type","part"},{"name",name}});
        const auto source_id = f.run("construction.create",
            {{"kind","point"},{"name","External source"},{"values",{{"z",4}}}}).at("construction").get<std::string>();
        auto& session = f.state().session;
        const auto source_origin = session.document().find_construction(source_id)->container_origin.id;
        const auto path_id = f.run("construction.create",
            {{"kind","curve3d"},{"name","Trajectory"},
                {"points",Json::array({Json{{"values",{{"z",4}}}},Json{{"values",{{"z",24}}}}})}})
                .at("construction").get<std::string>();
        const auto first_id = session.document().find_construction(path_id)->curve_points.front().id;
        f.run("construction.reference.set", {{"construction",first_id},{"index",0},
            {"reference",{{"owner",source_origin},{"key","point"}}}});
        const auto original = *session.document().find_construction(path_id);
        const auto id = f.live.active_document_id();
        auto owner = path_id;
        if (as_sweep) {
            auto sweep = test_support::sweep_fixture(document::FeatureKind::Sweep3D);
            sweep.placement = workspace::read_placement(f.live,id,path_id).placement;
            document::PartDocument::set_sweep3d_owned_path(sweep, original);
            sweep.sweep3d.profiles.front().point_id = first_id;
            require(document::PartDocument::reframe_sweep3d_profile(sweep,0),"Cannot frame release fixture");
            owner = sweep.id;
            workspace::convert_curve_to_sweep(f.live,kernel,id,std::move(sweep));
        }
        const auto route = [&](const auto& part) -> const document::ConstructionObject& {
            return as_sweep ? part.find_container(owner)->sweep3d.path : *part.find_construction(owner);
        };
        const auto before = route(session.document());
        const auto volume = as_sweep ? f.volume() : 0.;
        const auto revision = session.revision();
        require(workspace::release_trajectory_points(f.live,kernel,id,owner) &&
            session.revision()==revision+1, "Point release is not one history transaction");
        const auto check = [&](const auto& part) {
            const auto& points = route(part).curve_points;
            require(points.front().references.empty() && points.front().id == first_id &&
                    points.front().origin == before.curve_points.front().origin &&
                    points.front().rotation == before.curve_points.front().rotation &&
                    points.back() == before.curve_points.back(),
                    "Point release moved or replaced trajectory points");
        };
        check(session.document());
        if (as_sweep) near(f.volume(), volume);
        require(!workspace::release_trajectory_points(f.live,kernel,id,owner) &&
            session.revision()==revision+1, "Repeated release created an Undo transaction");
        f.run("undo");
        require(route(session.document()).curve_points == before.curve_points,
            "Undo did not restore point references");
        f.run("redo");
        check(session.document());
        f.run("save");
        check(document::PartDocument::load(directory/(name+".prtz")));
    }
}

void verify_creation(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel, directory); f.run("new", {{"type", "part"}, {"name", "sweep-created"}});
    const auto path = f.run("construction.create", {{"kind", "curve3d"}, {"name", "Source path"},
        {"values", {{"x", 7}, {"y", -3}, {"z", 8}, {"rotation_y", 30}}},
        {"points", Json::array({Json{{"values", {{"z", 0}}}}, Json{{"values", {{"z", 20}}}}})}});
    const auto path_id = path.at("construction").get<std::string>();
    const auto sketch = f.run("sketch.create", {{"name", "Source profile"}, {"plane", "XY"}}).at("sketch").get<std::string>();
    const auto circle = f.run("sketch.circle.create", {{"sketch", sketch}, {"center", {0, 0}}, {"radius_mm", 2}}).at("geometry").get<std::string>();
    const auto before = f.state().session.document();
    const auto first = path.at("children")[0];
    const Json create = {{"source_path", path_id}, {"profiles", Json::array({Json{{"sketch", sketch}, {"point", first}}})}, {"name", "Created Sweep"}};
    auto dependency = before;
    auto consumer = document::PartDocument::create_construction(document::ConstructionKind::Point);
    const auto* original_path = dependency.find_construction(path_id);
    consumer.references.push_back({{}, original_path->curve_points.front().container_origin.id, "point", 0, false});
    dependency.insert_history_entry(document::PartHistoryKind::Construction, consumer.id);
    dependency.constructions.push_back(consumer);
    f.state().session.commit(std::move(dependency), f.state().session.calculated_boundaries());
    f.reject("sweep3d.create", create, "input_in_use"); f.run("undo");
    auto invalid = create; invalid["profiles"][0]["point"] = "foreign-point";
    f.reject("sweep3d.create", invalid, "invalid_profile");
    invalid = create; invalid["profiles"][0]["incoming"] = true;
    f.reject("sweep3d.create", invalid, "invalid_profile");
    const auto result = f.run("sweep3d.create", create);
    const auto id = result.at("container").get<std::string>();
    near(f.volume(), 80 * std::numbers::pi);
    const auto& created = f.state().session.document();
    require(created.history.size() == 1 && created.sketches.empty() && created.constructions.empty(),
        "Sweep creation duplicated its standalone inputs");
    const auto& feature = created.history.front();
    require(feature.id == id && feature.sweep3d.path.id == path_id && feature.sweep3d.path.origin == kernel::Vec3{} &&
        feature.placement.x == 7 && std::abs(feature.placement.rotation_y - 30) < 1e-10 && feature.sweep3d.profiles.front().sketch_id == sketch,
        "Sweep creation lost native identities or applied path placement twice");
    const auto owned = sketcher::Sketch::from_serialized(feature.sweep3d.profiles.front().sketch_serialized);
    require(owned.owner_container_id == id && owned.circles.front().id == circle,
        "Sweep creation changed original curve identity or Sketch ownership");
    kernel::ModelEnvelope bounds;
    for (const auto& point : f.state().session.calculated_boundaries().back().mesh.vertices) bounds.include(point);
    require(bounds.valid && std::abs(bounds.minimum.x - (7 - std::sqrt(3.0))) < .05 &&
        std::abs(bounds.maximum.z - (9 + 10 * std::sqrt(3.0))) < .05,
        "Created Sweep body does not occupy the original path frame");
    require(f.run("construction.get", {{"construction", path_id}}).at("owning_feature") == id,
        "Created path lost its owning feature query");
    for (const auto& referenced_owner : {feature.sweep3d.path.curve_points.front().container_origin.id, sketch}) {
        auto dependent = f.state().session.document();
        auto child = document::PartDocument::create_construction(document::ConstructionKind::Point);
        child.references.push_back({{}, referenced_owner, "point", 0, false});
        dependent.insert_history_entry(document::PartHistoryKind::Construction, child.id);
        dependent.constructions.push_back(child);
        f.state().session.commit(std::move(dependent), f.state().session.calculated_boundaries());
        f.reject("history.can_move", {{"object", child.id}, {"before", id}}, "history_dependency");
        f.reject("history.move", {{"object", child.id}, {"before", id}}, "history_dependency");
        f.run("undo");
    }
    f.run("undo");
    require(f.state().session.document().history == before.history && f.state().session.document().constructions == before.constructions &&
        std::ranges::equal(f.state().session.document().sketches, before.sketches, [](const auto& a, const auto& b) { return a.serialized() == b.serialized(); }) && f.state().session.document().body_history == before.body_history,
        "Sweep creation Undo did not restore all native inputs");
    f.run("redo"); near(f.volume(), 80 * std::numbers::pi); f.run("save");
    const auto saved = document::PartDocument::load(directory / "sweep-created.prtz");
    require(saved.history == f.state().session.document().history && saved.sketches.empty() && saved.constructions.empty(),
        "Created Sweep native persistence duplicated or lost adopted inputs");
}
void verify_creation_profiles(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel, directory); f.run("new", {{"type", "part"}, {"name", "sweep-created-profiles"}});
    auto feature = test_support::sweep_fixture(document::FeatureKind::Sweep3D);
    auto section = sketcher::Sketch::create_default(); section.owner_container_id = feature.id;
    static_cast<void>(section.add_circle(0, 0, 3));
    feature.sweep3d.profiles.push_back({kernel::make_stable_id(), feature.sweep3d.path.curve_points.back().id,
        section.id, section.serialized()});
    feature.sweep3d.path.curve_points.front().references.push_back(
        {{}, feature.sweep3d.path.container_origin.id, "origin:plane:xy", 0, true});
    auto sources = test_support::standalone_sweep_sources(feature); sources.name = "sweep-created-profiles"; sources.document_id = f.live.active_document_id();
    f.state().session.commit(sources, {});
    Json profiles = Json::array();
    for (const auto& profile : feature.sweep3d.profiles)
        profiles.push_back({{"sketch", profile.sketch_id}, {"point", profile.point_id}});
    const Json create = {{"source_path", feature.sweep3d.path.id}, {"profiles", profiles}};
    f.run("history.suppress", {{"object", feature.sweep3d.path.id}, {"suppressed", true}});
    f.reject("sweep3d.create", create, "inactive_input"); f.run("undo");
    f.run("body.create", {{"name", "Other"}});
    f.reject("sweep3d.create", create, "inactive_body"); f.run("undo");
    const auto id = f.run("sweep3d.create", create).at("container").get<std::string>();
    // Frustum: L*pi*(r1*r1+r1*r2+r2*r2)/3.
    near(f.volume(), 380 * std::numbers::pi / 3, 1e-6);
    const auto& saved = f.state().session.document();
    require(saved.history.size() == 1 && saved.sketches.empty() && saved.constructions.empty() &&
        saved.find_container(id)->sweep3d.profiles.size() == 2 &&
        saved.find_container(id)->sweep3d.path.curve_points.front().references == feature.sweep3d.path.curve_points.front().references,
        "Multi-profile adoption lost a profile or path-local reference");
    f.run("undo");
    require(f.state().session.document().history == sources.history && f.state().session.document().constructions == sources.constructions,
        "Multi-profile Undo lost standalone inputs");
    // A structurally valid open Sketch cannot produce this Solid. Retain the
    // failed definition and its adopted sources; Undo restores those sources
    // for subsequent successful Thin creation.
    feature.sweep3d.profiles.resize(1);
    section = sketcher::Sketch::create_default(); section.owner_container_id = feature.id;
    static_cast<void>(section.add_segment(-2, 0, 2, 0));
    feature.sweep3d.profiles.front().sketch_id = section.id;
    feature.sweep3d.profiles.front().sketch_serialized = section.serialized();
    sources = test_support::standalone_sweep_sources(feature); sources.name = "sweep-created-profiles"; sources.document_id = f.live.active_document_id();
    f.state().session.commit(sources, {});
    Json open = {{"source_path", feature.sweep3d.path.id},
        {"profiles", Json::array({Json{{"sketch", section.id}, {"point", feature.sweep3d.profiles.front().point_id}}})}};
    const auto failed=f.run("sweep3d.create",open).at("container").get<std::string>();
    const auto* failed_definition=f.state().session.document().find_container(failed);
    require(failed_definition&&f.state().session.calculated_boundaries().back().calculation_errors.contains(failed),
        "Failed Solid creation lost its definition or diagnostic");
    const auto adopted=sketcher::Sketch::from_serialized(failed_definition->sweep3d.profiles.front().sketch_serialized);
    require(adopted.id==section.id&&adopted.owner_container_id==failed&&adopted.points==section.points&&adopted.segments==section.segments,
        "Failed Solid creation lost native source geometry or assigned the wrong owner");
    f.run("undo");
    require(f.state().session.document().constructions == sources.constructions &&
        f.state().session.document().sketches.front().serialized() == sources.sketches.front().serialized(),
        "Failed Solid Undo lost the open profile or path");
    open["result_type"] = "thin"; open["thin_mode"] = "symmetric"; open["thickness_mm"] = .5;
    f.run("sweep3d.create", open); near(f.volume(), 40);
}
void verify_profile_management(const kernel::OcctKernel& kernel, const fs::path& directory, document::FeatureKind kind) {
    const bool planar = kind == document::FeatureKind::Sweep2D;
    const std::string prefix = planar ? "sweep2d" : "sweep3d";
    Fixture f(kernel, directory); f.run("new", {{"type", "part"}, {"name", prefix + "-profiles"}});
    // Put the adopted Sketch before the Sweep to exercise the shifted history
    // validation boundary when its standalone container is removed.
    const auto source_id = f.run("sketch.create", {{"name", "End profile"}, {"plane", "XY"}}).at("sketch").get<std::string>();
    f.run("sketch.circle.create", {{"sketch", source_id}, {"center", {0, 0}}, {"radius_mm", 3}});
    auto feature = test_support::sweep_fixture(kind); const auto id = feature.id;
    workspace::commit_sweep(f.live, kernel, f.live.active_document_id(), feature, workspace::SweepEditMode::Create);
    const auto query = [&] { return f.run(prefix + ".get", {{"container", id}}); };
    const auto details = query(); const auto first_profile = details.at("profiles")[0].at("profile").get<std::string>();
    const auto end = details.at("stations").back();
    require(details.at("stations_valid") == true && details.at("stations").size() == 2 &&
        details.at("station_coordinate_owner") == (planar ? details.at("body") : details.at("path")),
        "Sweep station query omitted native station IDs or coordinate ownership");
    const auto update = [&](Json profiles) { return f.run(prefix + ".set", {{"container", id}, {"profiles", std::move(profiles)}}); };
    const auto reject = [&](Json profiles, const char* code) {
        f.reject(prefix + ".set", {{"container", id}, {"profiles", std::move(profiles)}}, code);
    };
    const Json keep = {{"profile", first_profile}};
    const auto before = f.state().session.document();
    const auto result = update(Json::array({keep, Json{{"sketch", source_id}, {"point", end.at("point")}, {"incoming", end.at("incoming")}}}));
    near(f.volume(), 380 * std::numbers::pi / 3, 1e-6);
    const auto second_profile = result.at("profiles")[1].at("profile").get<std::string>();
    require(result.at("profiles")[1].at("sketch") == source_id && f.state().session.document().history.size() == 1 &&
        f.state().session.document().sketches.empty(), "Profile adoption duplicated or replaced native Sketch identity");
    f.run("undo"); near(f.volume(), 80 * std::numbers::pi);
    require(f.state().session.document().history == before.history &&
        f.state().session.document().sketches.front().serialized() == before.sketches.front().serialized(),
        "Profile adoption Undo did not restore the standalone Sketch");
    f.run("redo"); near(f.volume(), 380 * std::numbers::pi / 3, 1e-6);
    reject(Json::array(), "invalid_profile");
    reject(Json::array({keep, keep}), "invalid_sketch_owner");
    reject(Json::array({Json{{"profile", "foreign"}}}), "profile_not_found");
    reject(Json::array({Json{{"profile", first_profile}, {"incoming", 1}}}), "invalid_profile");
    reject(Json::array({Json{{"profile", first_profile}, {"sketch", source_id}}}), "invalid_profile");
    reject(Json::array({Json{{"profile", first_profile}, {"point", "foreign-point"}}}), "invalid_profile");
    if (planar) {
        // The retained endpoint profile also defines the leading span, so a
        // direction change does not require moving or duplicating its Sketch.
        update(Json::array({Json{{"profile", second_profile}}}));
        near(f.volume(), 180 * std::numbers::pi, 1e-6);
        require(query().at("profiles").size() == 1 &&
            query().at("profiles")[0].at("profile") == second_profile,
            "Endpoint-only planar Sweep replaced its authored profile");
        f.run("undo"); near(f.volume(), 380 * std::numbers::pi / 3, 1e-6);
    } else reject(Json::array({Json{{"profile", second_profile}}}), "sweep_rejected");
    if (!planar) reject(Json::array({keep, Json{{"profile", second_profile}, {"point", details.at("stations")[0].at("point")},
        {"incoming", !details.at("stations")[0].at("incoming").get<bool>()}}}), "invalid_profile");
    update(Json::array({keep})); near(f.volume(), 80 * std::numbers::pi);
    require(query().at("profiles").size() == 1, "Removed profile remained owned by the Sweep");
    // An independently drawn Sketch after the feature may be adopted, but a
    // reference to that feature or later history must not create a cycle.
    const auto late = f.run("sketch.create", {{"name", "Dependent profile"}, {"plane", "XY"}}).at("sketch").get<std::string>();
    f.run("sketch.circle.create", {{"sketch", late}, {"center", {0, 0}}, {"radius_mm", 3}});
    auto dependent = f.state().session.document();
    const auto source = std::ranges::find(dependent.sketches, late, &sketcher::Sketch::id);
    dependent.find_container(source->owner_container_id)->placement.references.push_back(
        {{}, feature.container_origin.id, "origin:plane:xy", 0, true});
    f.state().session.commit(std::move(dependent), f.state().session.calculated_boundaries());
    const Json with_late = Json::array({keep, Json{{"sketch", late}, {"point", end.at("point")}, {"incoming", end.at("incoming")}}});
    reject(with_late, "history_dependency"); f.run("undo");
    update(with_late); near(f.volume(), 380 * std::numbers::pi / 3, 1e-6);
    const auto moved_profile = query().at("profiles")[1].at("profile");
    std::string middle;
    if (planar) {
        middle = f.run("sketch.point.create", {{"sketch", query().at("path_sketch")}, {"position", {0, 10}}}).at("point").get<std::string>();
    } else {
        f.run("sweep3d.set", {{"container", id}, {"path", {{"points", Json::array({
            Json{{"construction", feature.sweep3d.path.curve_points.front().id}}, Json{{"values", {{"z", 10}}}},
            Json{{"construction", feature.sweep3d.path.curve_points.back().id}}})}}}});
        middle = f.run("construction.get", {{"construction", feature.sweep3d.path.id}}).at("children")[1].get<std::string>();
    }
    const auto stations = query().at("stations");
    const auto station = std::ranges::find_if(stations, [&](const auto& entry) { return entry.at("point") == middle; });
    require(station != stations.end(), "New native path Point has no profile station");
    update(Json::array({keep, Json{{"profile", moved_profile}, {"point", middle}, {"incoming", station->at("incoming")}}}));
    // The first half is a frustum; after its new station the R3 section is inherited.
    near(f.volume(), 460 * std::numbers::pi / 3, 1e-6);
    require(query().at("profiles")[1].at("profile") == moved_profile && query().at("profiles")[1].at("point") == middle,
        "Moving a profile to a different station replaced its native identity");
    update(Json::array({keep})); near(f.volume(), 80 * std::numbers::pi);
    const auto& current = *f.state().session.document().find_container(id);
    const auto& profile = planar ? current.sweep2d.profiles.front() : current.sweep3d.profiles.front();
    auto sketch = sketcher::Sketch::from_serialized(profile.sketch_serialized);
    const auto sketch_id = sketch.id, circle_id = sketch.circles.front().id;
    for (int i = 0; i < 4; ++i) {
        const double a = i * std::numbers::pi / 2;
        const auto point = f.run("sketch.point.create", {{"sketch", sketch_id}, {"position", {2 * std::cos(a), 2 * std::sin(a)}}}).at("point");
        f.run("sketch.constraint.create", {{"sketch", sketch_id}, {"kind", "point_on_circle"},
            {"points", Json::array({point})}, {"geometry", Json::array({circle_id})}});
    }
    sketch = workspace::document_sketch(f.live, f.live.active_document_id(), sketch_id);
    const auto order = document::sweep3d_profile_correspondence(sketch);
    require(order.point_ids.size() == 4, "Circle profile has no native correspondence points");
    const auto start = order.point_ids[1];
    update(Json::array({Json{{"profile", first_profile}, {"start_point", start}}})); near(f.volume(), 80 * std::numbers::pi);
    require(query().at("profiles")[0].at("start_point") == start, "Profile correspondence start was not committed");
    reject(Json::array({Json{{"profile", first_profile}, {"start_point", "foreign-point"}}}), "sweep_rejected");
    f.run("save");
    const auto saved = document::PartDocument::load(directory / (prefix + "-profiles.prtz"));
    require(saved.history == f.state().session.document().history, "Profile list or correspondence did not persist");

}
void same_frame(const sketcher::Sketch& actual, const sketcher::Sketch& expected) {
    const auto vector = [](const auto& a, const auto& b) { near(a.x,b.x);near(a.y,b.y);near(a.z,b.z); };
    vector(actual.resolved_origin,expected.resolved_origin);vector(actual.resolved_normal,expected.resolved_normal);
    vector(actual.resolved_x_axis,expected.resolved_x_axis);vector(actual.resolved_y_axis,expected.resolved_y_axis);
    require(actual.id==expected.id && actual.points==expected.points && actual.segments==expected.segments &&
        actual.external_references==expected.external_references && actual.constraints==expected.constraints &&
        actual.arcs==expected.arcs && actual.bsplines==expected.bsplines && actual.circles==expected.circles,
        "Adopting the path changed its original local geometry, constraints or identity");
}
void verify_planar_creation(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel,directory); f.run("new",{{"type","part"},{"name","sweep2d-created"}});
    unsigned scenario=0;
    for(const auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ,sketcher::SketchPlane::YZ})
    for(const auto reference_count:{0,1,3})for(const auto back:{false,true})for(int turns=0;turns<4;++turns) {
        ++scenario;
        auto feature=test_support::sweep_fixture(document::FeatureKind::Sweep2D);
        auto sources=test_support::standalone_sweep_sources(feature);
        sources.document_id=f.live.active_document_id();sources.name="sweep2d-created";
        auto& source=sources.sketches.front();source.plane=plane;source.plane_offset=3;
        auto& p=sources.history.front().placement;
        p.x=7;p.y=-3;p.z=8;p.absolute_rotation_x=13;p.absolute_rotation_y=27;p.absolute_rotation_z=-19;
        p.orientation_back=back;p.orientation_quarter_turns=turns;
        p.rotation_offset_x=11;p.rotation_offset_y=23;p.rotation_offset_z=7;
        if(reference_count) {
            const std::string first=plane==sketcher::SketchPlane::XY?"origin:plane:xy":plane==sketcher::SketchPlane::XZ?"origin:plane:xz":"origin:plane:yz";
            const auto add=[&](const std::string& key,double offset,const std::string& role) {
                document::ConstructionReference r{{},sources.document_id+":origin",key,offset,true};
                r.orientation_drives_rotation=true;r.orientation_role=role;p.references.push_back(r);
            };
            add(first,5,"front");
            if(reference_count==3)for(const std::string key:{"origin:plane:xy","origin:plane:xz","origin:plane:yz"})
                if(key!=first)add(key,2,p.references.size()==1?"top":"none");
        }
        // Inputs are measured in a nontrivial owning Body frame as well.
        auto body=*sources.body_history.find(sources.body_history.active_body_id());
        body.scope.placement.x=100;body.scope.placement.absolute_rotation_z=40;
        sources.body_history.update_body(std::move(body));sources.set_body_history(sources.body_history);
        auto calculated=workspace::calculate_part_with_resolved_references(kernel,sources);
        const auto expected=sources.sketches.front();const auto original=sources;
        const auto profile=sources.sketches.back().id;
        const auto first_point=expected.segments.front().first_point_id;
        f.state().session.commit(std::move(sources),std::move(calculated));
        const Json create={{"source_path",expected.id},{"profiles",Json::array({Json{{"sketch",profile},{"point",first_point}}})}};
        try {
            const auto before=f.state().session.revision();
            const auto result=f.run("sweep2d.create",create);const auto id=result.at("container").get<std::string>();
            near(f.volume(),80*std::numbers::pi);
            const auto& part=f.state().session.document();const auto* adopted=part.find_container(id);
            require(adopted && part.sketches.empty() && part.history.size()==1 && result.at("path_sketch")==expected.id &&
                f.state().session.revision()==before+1,"2D adoption duplicated inputs or did not create one transaction");
            same_frame(sketcher::Sketch::from_serialized(adopted->sweep2d.path_sketch),expected);
            require(result.at("profiles")[0].at("sketch")==profile,"2D adoption replaced the profile identity");
            f.run("undo");require(f.state().session.document().history==original.history &&
                std::ranges::equal(f.state().session.document().sketches,original.sketches,[](const auto& a,const auto& b){return a.serialized()==b.serialized();}) && f.state().session.document().body_history==original.body_history,
                "2D creation Undo did not restore exact standalone inputs");
            f.run("redo");near(f.volume(),80*std::numbers::pi);
            if(scenario==72) {
                auto changed_source=original;changed_source.history.front().placement.references.front().offset+=4;
                static_cast<void>(workspace::calculate_part_with_resolved_references(kernel,changed_source));
                f.run("placement.set",{{"object",id},{"values",{{"reference_offset:0",9}}}});
                same_frame(sketcher::Sketch::from_serialized(f.state().session.document().find_container(id)->sweep2d.path_sketch),changed_source.sketches.front());
                near(f.volume(),80*std::numbers::pi);f.run("undo");
                f.run("save");auto saved=document::PartDocument::load(directory/"sweep2d-created.prtz");
                require(saved.history==f.state().session.document().history && saved.sketches.empty(),"2D creation save changed the owned path or profile");
                const auto cold=workspace::calculate_part_with_resolved_references(kernel,saved);
                near(measured_volume(kernel,cold.back()),80*std::numbers::pi);
                same_frame(sketcher::Sketch::from_serialized(saved.find_container(id)->sweep2d.path_sketch),expected);
            }
        } catch(const std::exception& error) {throw std::runtime_error("2D create frame scenario "+std::to_string(scenario)+": "+error.what());}
    }
    f.run("undo");
    const auto before=f.state().session.document();const auto path=before.sketches.front();const auto profile=before.sketches.back().id;
    const Json create={{"source_path",path.id},{"profiles",Json::array({Json{{"sketch",profile},{"point",path.segments.front().first_point_id}}})}};
    auto invalid=create;invalid["source_path"]="absent";f.reject("sweep2d.create",invalid,"sketch_not_found");
    invalid=create;invalid["profiles"][0]["point"]="absent";f.reject("sweep2d.create",invalid,"invalid_profile");
    invalid=create;invalid["profiles"][0]["sketch"]=path.id;f.reject("sweep2d.create",invalid,"invalid_sketch_owner");
    invalid=create;invalid["profiles"]=Json::array();f.reject("sweep2d.create",invalid,"invalid_profile");
    auto dependent=before;auto consumer=document::PartDocument::create_construction(document::ConstructionKind::Point);
    consumer.references.push_back({{},before.history.front().container_origin.id,"origin:point",0,false});
    dependent.constructions.push_back(consumer);dependent.insert_history_entry(document::PartHistoryKind::Construction,consumer.id);
    f.state().session.commit(std::move(dependent),f.state().session.calculated_boundaries());
    f.reject("sweep2d.create",create,"input_in_use");f.run("undo");
    auto suppressed=before;suppressed.sketches.front().suppressed=true;
    f.state().session.commit(std::move(suppressed),f.state().session.calculated_boundaries());
    f.reject("sweep2d.create",create,"inactive_input");f.run("undo");
    f.run("body.create",{{"name","Other"}});f.reject("sweep2d.create",create,"inactive_body");f.run("undo");
}
void verify_planar_curved_creation(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","sweep2d-created-arc"}});
    auto feature=test_support::sweep_fixture(document::FeatureKind::Sweep2D);
    auto path=sketcher::Sketch::create_default();path.owner_container_id=feature.id;
    static_cast<void>(path.add_arc(10,0,0,0,10,10,false,1e-6,true));
    feature.sweep2d.path_sketch=path.serialized();
    const auto station=document::PartDocument::sweep2d_route(feature).stations.front();
    feature.sweep2d.profiles.front().point_id=station.point_id;
    feature.sweep2d.profiles.front().incoming=station.incoming;
    auto sources=test_support::standalone_sweep_sources(feature);sources.document_id=f.live.active_document_id();sources.name="sweep2d-created-arc";
    sources.resolve_constructions();const auto expected=sources.sketches.front();const auto profile=sources.sketches.back().id;
    f.state().session.commit(std::move(sources),{});
    const Json create={{"source_path",path.id},{"profiles",Json::array({Json{{"sketch",profile},{"point",station.point_id},{"incoming",station.incoming}}})}};
    const auto id=f.run("sweep2d.create",create).at("container").get<std::string>();
    near(f.volume(),20*std::numbers::pi*std::numbers::pi,2e-3);
    same_frame(sketcher::Sketch::from_serialized(f.state().session.document().find_container(id)->sweep2d.path_sketch),expected);
    f.run("save");auto saved=document::PartDocument::load(directory/"sweep2d-created-arc.prtz");
    require(saved.history==f.state().session.document().history,"Arc path changed during native save");
    const auto cold=workspace::calculate_part_with_resolved_references(kernel,saved);
    near(measured_volume(kernel,cold.back()),20*std::numbers::pi*std::numbers::pi,2e-3);
    f.run("undo");auto thin=create;thin["result_type"]="thin";thin["thin_mode"]="symmetric";thin["thickness_mm"]=.5;
    f.run("sweep2d.create",thin);near(f.volume(),10*std::numbers::pi*std::numbers::pi,2e-3);
}
Json helical_create_arguments(const document::PartDocument& sources, const document::HistoryContainer& feature) {
    return {{"base_sketch",sources.sketches[0].id},{"guide_sketch",sources.sketches[1].id},
        {"profile_sketch",sources.sketches[2].id},{"circle",feature.helical.circle_id},
        {"start_point",feature.helical.start_point_id},{"guide_start_point",feature.helical.guide_start_point_id}};
}
void verify_helical_source_frames() {
    unsigned scenario=0;
    for(const auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ,sketcher::SketchPlane::YZ})
    for(const auto reference_count:{0,1,3})for(const auto back:{false,true})for(int turns=0;turns<4;++turns) {
        ++scenario;const auto definition=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
        auto sources=test_support::standalone_sweep_sources(definition);
        auto& base=sources.sketches.front();base.plane=plane;base.plane_offset=-3;
        auto& p=sources.history.front().placement;
        p.x=7;p.y=-3;p.z=8;p.absolute_rotation_x=13;p.absolute_rotation_y=27;p.absolute_rotation_z=-19;
        p.orientation_back=back;p.orientation_quarter_turns=turns;p.rotation_offset_x=11;p.rotation_offset_y=23;p.rotation_offset_z=7;
        if(reference_count) {
            const std::string first=plane==sketcher::SketchPlane::XY?"origin:plane:xy":plane==sketcher::SketchPlane::XZ?"origin:plane:xz":"origin:plane:yz";
            const auto add=[&](const std::string& key,const std::string& role) {
                document::ConstructionReference r{{},sources.document_id+":origin",key,5,true};
                r.orientation_drives_rotation=true;r.orientation_role=role;p.references.push_back(r);
            };
            add(first,"front");if(reference_count==3)for(const std::string key:{"origin:plane:xy","origin:plane:xz","origin:plane:yz"})
                if(key!=first)add(key,p.references.size()==1?"top":"none");
        }
        sources.resolve_constructions();
        try {
            auto feature=workspace::helical_from_sources(sources,{{sources.sketches[0].id,sources.sketches[1].id,sources.sketches[2].id},
                definition.helical.circle_id,definition.helical.start_point_id,definition.helical.guide_start_point_id});
            require(document::resolve_placement(feature.placement,sources.origin_viewer_mesh().original_references),"Helical source placement did not resolve");
            document::PartDocument::reframe_helical_sketches(feature);
            const auto adopted=sketcher::Sketch::from_serialized(feature.helical.sketches[0]);
            same_frame(adopted,sources.sketches.front());near(adopted.plane_offset,-3);
        } catch(const std::exception& error) {throw std::runtime_error("Helical source frame "+std::to_string(scenario)+": "+error.what());}
    }
}
void verify_helical_guide_redraw(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","helical-redrawn-guide"}});
    auto feature=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
    const auto id=feature.id,owner=f.live.active_document_id();
    workspace::commit_sweep(f.live,kernel,owner,feature,workspace::SweepEditMode::Create);
    const auto guide_id=sketcher::Sketch::from_serialized(feature.helical.sketches[1]).id;
    for(double height:{12.,8.,10.}) {
        const auto before=*f.state().session.document().find_container(id);
        std::string endpoint;
        require(workspace::mutate_document_sketch(f.live,owner,guide_id,[&](auto& guide) {
            guide.remove_geometry(guide.segments.front().id);
            static_cast<void>(guide.add_segment(0,0,0,height));endpoint=guide.segments.front().first_point_id;
        }),"Guide redraw was not committed");
        const auto updated=*f.state().session.document().find_container(id);
        require(updated.helical.guide_start_point_id==endpoint&&endpoint!=before.helical.guide_start_point_id,
            "Owned Sketch transaction retained the deleted guide start");
        f.run("undo");require(f.state().session.document().find_container(id)->helical==before.helical,"Undo lost the old guide reference or frame");
        f.run("redo");require(f.state().session.document().find_container(id)->helical==updated.helical,"Redo lost the new guide reference or frame");
        f.run("regenerate");near(f.volume(),std::numbers::pi*.25*height*std::hypot(4*std::numbers::pi,1.),1e-3);
        f.run("save");const auto reopened=document::PartDocument::load(directory/"helical-redrawn-guide.prtz");
        require(reopened.find_container(id)->helical.guide_start_point_id==endpoint,"Save/reopen lost the redrawn guide start");
    }
    std::cout<<"Owned Helical guide redraw, regeneration, Undo/Redo and native reopening passed\n";
}
void verify_helical_creation(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","helical-created"}});
    const auto definition=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
    auto sources=test_support::standalone_sweep_sources(definition);sources.document_id=f.live.active_document_id();sources.name="helical-created";
    sources.sketches.front().plane_offset=3;
    auto& p=sources.history.front().placement;p.x=7;p.y=-3;p.z=8;p.absolute_rotation_y=30;p.orientation_back=true;
    auto body=*sources.body_history.find(sources.body_history.active_body_id());body.scope.placement.x=100;body.scope.placement.absolute_rotation_z=40;
    sources.body_history.update_body(std::move(body));sources.set_body_history(sources.body_history);
    auto cache=workspace::calculate_part_with_resolved_references(kernel,sources);
    const auto original=sources;const auto expected=sources.sketches.front();const auto args=helical_create_arguments(sources,definition);
    f.state().session.commit(std::move(sources),std::move(cache));
    const auto volume=[](double pitch){return std::numbers::pi*.25*std::hypot(2*std::numbers::pi*10*10/pitch,10);};
    auto invalid=args;invalid["guide_sketch"]="absent";f.reject("helical.create",invalid,"sketch_not_found");
    invalid=args;invalid["guide_sketch"]=expected.id;f.reject("helical.create",invalid,"invalid_sketch_owner");
    invalid=args;invalid["circle"]="absent";f.reject("helical.create",invalid,"sweep_rejected");
    invalid=args;invalid["guide_start_point"]="absent";f.reject("helical.create",invalid,"sweep_rejected");
    invalid=args;invalid["pitch_mm"]=0;f.reject("helical.create",invalid,"invalid_arguments");
    invalid=args;invalid["base_offset_mm"]=1000001;f.reject("helical.create",invalid,"invalid_arguments");
    auto inactive=original;inactive.sketches.front().suppressed=true;f.state().session.commit(std::move(inactive),f.state().session.calculated_boundaries());
    f.reject("helical.create",args,"inactive_input");f.run("undo");
    f.run("body.create",{{"name","Other"}});f.reject("helical.create",args,"inactive_body");f.run("undo");
    auto dependent=original;auto consumer=document::PartDocument::create_construction(document::ConstructionKind::Point);
    consumer.references.push_back({{},original.history.front().container_origin.id,"origin:point",0,false});
    dependent.constructions.push_back(consumer);dependent.insert_history_entry(document::PartHistoryKind::Construction,consumer.id);
    f.state().session.commit(std::move(dependent),f.state().session.calculated_boundaries());
    f.reject("helical.create",args,"input_in_use");f.run("undo");
    const auto revision=f.state().session.revision();
    const auto created=f.run("helical.create",args);const auto id=created.at("container").get<std::string>();
    const auto& part=f.state().session.document();const auto& feature=*part.find_container(id);
    require(part.history.size()==1 && part.sketches.empty() && f.state().session.revision()>revision,
        "Helical creation duplicated standalone inputs or created multiple transactions");
    same_frame(sketcher::Sketch::from_serialized(feature.helical.sketches[0]),expected);near(f.volume(),volume(5),1e-3);
    for(std::size_t i=0;i<3;++i)require(created.at("sketches")[i]==original.sketches[i].id &&
        sketcher::Sketch::from_serialized(feature.helical.sketches[i]).owner_container_id==id,"Helical creation changed source Sketch identity or ownership");
    f.run("undo");require(f.state().session.document().history==original.history &&
        std::ranges::equal(f.state().session.document().sketches,original.sketches,[](const auto& a,const auto& b){return a.serialized()==b.serialized();}),
        "Helical Undo lost exact source Sketches");
    f.run("redo");near(f.volume(),volume(5),1e-3);
    const auto placement=f.state().session.document().find_container(id)->placement;
    f.run("helical.set",{{"container",id},{"base_offset_mm",-5},{"pitch_mm",10},{"left_handed",true}});
    near(f.volume(),volume(10),1e-3);
    const auto& changed=*f.state().session.document().find_container(id);
    require(changed.placement==placement,"Helical base offset moved the owning container");
    const auto base=sketcher::Sketch::from_serialized(changed.helical.sketches[0]);near(base.plane_offset,-5);
    near(base.resolved_origin.x,expected.resolved_origin.x-8*expected.resolved_normal.x);
    near(base.resolved_origin.y,expected.resolved_origin.y-8*expected.resolved_normal.y);
    near(base.resolved_origin.z,expected.resolved_origin.z-8*expected.resolved_normal.z);
    f.reject("helical.set",{{"container",id},{"guide_start_point","absent"}},"sweep_rejected");
    f.reject("helical.set",{{"container",id},{"base_offset_mm",true}},"invalid_arguments");
    auto locked=f.state().session.document();locked.find_container(id)->value_locks.insert("base_offset");
    f.state().session.commit(std::move(locked),f.state().session.calculated_boundaries());
    f.reject("helical.set",{{"container",id},{"base_offset_mm",4}},"value_locked");
    f.run("save");auto saved=document::PartDocument::load(directory/"helical-created.prtz");
    require(saved.history==f.state().session.document().history && saved.sketches.empty(),"Helical save lost parameters or owned Sketch frames");
    const auto recalculated=workspace::calculate_part_with_resolved_references(kernel,saved);
    near(measured_volume(kernel,recalculated.back()),volume(10),1e-3);
    same_frame(sketcher::Sketch::from_serialized(saved.find_container(id)->helical.sketches[0]),base);
}
void verify_path_plane(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel, directory); f.run("new", {{"type", "part"}, {"name", "sweep-path-plane"}});
    const auto plane = f.run("construction.create", {{"kind", "plane"}, {"name", "Offset plane"},
        {"base_plane", "xy"}, {"offset_mm", 3}, {"values", {{"z", 10}}}});
    const auto feature = test_support::sweep_fixture(document::FeatureKind::Sweep2D); const auto id = feature.id;
    workspace::commit_sweep(f.live, kernel, f.live.active_document_id(), feature, workspace::SweepEditMode::Create);
    const auto get = [&] { return f.run("sweep2d.get", {{"container", id}}); };
    const auto set = [&](Json plane) { return f.run("sweep2d.set", {{"container", id}, {"path_plane", std::move(plane)}}); };
    const auto reject = [&](Json plane, const char* code) { f.reject("sweep2d.set", {{"container", id}, {"path_plane", std::move(plane)}}, code); };
    const Json external = {{"owner", plane.at("entity")}, {"key", "plane"}, {"offset_mm", 2}};
    set(external); near(f.volume(), 80 * std::numbers::pi);
    const auto path = [&] { return sketcher::Sketch::from_serialized(f.state().session.document().find_container(id)->sweep2d.path_sketch); };
    near(path().resolved_origin.z, 15); near(path().resolved_normal.z, 1);
    require(get().at("path_plane").at("owner") == plane.at("entity"), "Path plane query changed original owner");
    f.run("undo"); require(get().at("path_plane").is_null(), "Path plane Undo lost the original local plane");
    f.run("redo"); near(path().resolved_origin.z, 15);
    f.run("construction.set", {{"construction", plane.at("construction")}, {"offset_mm", 6}});
    f.run("regenerate"); near(path().resolved_origin.z, 18); near(f.volume(), 80 * std::numbers::pi);
    f.run("sweep2d.set", {{"container", id}, {"placement", {{"x", 7}, {"y", -3}, {"z", 8}, {"rotation_y", 30}}},
        {"path_plane", {{"owner", feature.container_origin.id}, {"key", "origin:plane:xy"}, {"offset_mm", 4}}}});
    near(path().resolved_origin.x, 9); near(path().resolved_origin.y, -3); near(path().resolved_origin.z, 8 + 2 * std::sqrt(3.0));
    near(path().resolved_normal.x, .5); near(path().resolved_normal.z, std::sqrt(3.0) / 2);
    double low = 1e100, high = -1e100;
    for (const auto& vertex : f.state().session.calculated_boundaries().back().mesh.vertices) {
        const double projection = (vertex.x - 7) * .5 + (vertex.z - 8) * std::sqrt(3.0) / 2;
        low = std::min(low, projection); high = std::max(high, projection);
    }
    require(std::abs(low - 2) < .05 && std::abs(high - 6) < .05, "Sweep body did not follow its rotated and offset path plane");
    reject({{"owner", "missing"}, {"key", "plane"}}, "invalid_reference_source");
    reject({{"owner", id}, {"key", "plane"}}, "invalid_reference_source");
    reject({{"owner", plane.at("entity")}, {"key", "plane"}, {"instance_path", "foreign"}}, "invalid_reference");
    reject({{"owner", plane.at("entity")}}, "invalid_arguments");
    reject({{"owner", plane.at("entity")}, {"key", "plane"}, {"offset_mm", true}}, "invalid_arguments");
    reject({{"owner", plane.at("entity")}, {"key", "plane"}, {"offset_mm", 1000001}}, "invalid_arguments");
    const auto later = f.run("construction.create", {{"kind", "plane"}, {"name", "Later plane"}, {"base_plane", "xy"}});
    reject({{"owner", later.at("entity")}, {"key", "plane"}}, "invalid_reference_source");
    auto locked = f.state().session.document(); locked.find_container(id)->sweep2d.path_plane->offset_locked = true;
    f.state().session.commit(std::move(locked), f.state().session.calculated_boundaries());
    reject({{"owner", feature.container_origin.id}, {"key", "origin:plane:xy"}, {"offset_mm", 5}}, "value_locked");
    f.run("undo"); // Remove the deliberately injected transient lock before native round-trip.
    f.run("save"); const auto saved = document::PartDocument::load(directory / "sweep-path-plane.prtz");
    require(saved.history == f.state().session.document().history, "Path plane reference or offset did not persist");
    set(Json::object()); require(get().at("path_plane").is_null(), "Clearing the explicit path plane failed");
    near(f.volume(), 80 * std::numbers::pi);
}
void verify_original_path_plane(const kernel::OcctKernel& kernel, const fs::path& directory) {
    Fixture f(kernel, directory); f.run("new", {{"type", "part"}, {"name", "sweep-original-plane"}});
    const auto box = zima::test::rectangular_commands([&](const char* n,commands::Json a){return f.run(n,std::move(a));},{{"length_mm", "4"}, {"width_mm", "4"}, {"height_mm", "4"}}).at("container").get<std::string>();
    f.run("placement.set", {{"object", box}, {"values", {{"z", 40}}}});
    const auto faces = f.run("reference.list", {{"kind", "face"}, {"owner", box}}).at("items");
    Json top; double height = -1e100;
    for (const auto& item : faces) {
        const auto face = f.run("reference.get", {{"kind", "face"}, {"owner", box}, {"key", item.at("key")}});
        // The analytic plane axis does not encode the oriented face normal.
        // Select the physically highest horizontal face, independently of its
        // underlying surface axis sign or enumeration order.
        const auto z = face.at("surface").at("origin")[2].get<double>();
        if (std::abs(face.at("surface").at("axis")[2].get<double>()) > .9 && z > height) {
            top = {{"owner", box}, {"key", item.at("key")}, {"offset_mm", 3}};
            height = z;
        }
    }
    require(!top.is_null(), "Original top face missing from source box");
    const auto body = f.run("body.create", {{"name", "Sweep body"}}).at("body").get<std::string>();
    const auto feature = test_support::sweep_fixture(document::FeatureKind::Sweep2D);
    workspace::commit_sweep(f.live, kernel, f.live.active_document_id(), feature, workspace::SweepEditMode::Create);
    const auto set = [&](Json plane) { f.run("sweep2d.set", {{"container", feature.id}, {"path_plane", std::move(plane)}}); };
    const auto path = [&] { return sketcher::Sketch::from_serialized(f.state().session.document().find_container(feature.id)->sweep2d.path_sketch); };
    const double volume = f.volume(); set(top); near(f.volume(), volume);
    near(path().resolved_origin.z, height + 3); near(path().resolved_normal.z, 1);
    std::string offset_key; std::size_t row = 0;
    for (const auto& ref : f.state().session.document().body_history.find(body)->scope.placement.references) {
        if (ref.orientation_only) continue;
        if (ref.semantic_key == "origin:plane:xy" && ref.supports_offset) offset_key = "reference_offset:" + std::to_string(row);
        ++row;
    }
    require(!offset_key.empty(), "Body has no editable XY placement offset");
    f.run("placement.set", {{"object", body}, {"values", {{offset_key, 10}}}});
    near(f.state().session.document().body_history.find(body)->scope.placement.z, 10);
    near(path().resolved_origin.z, height - 7); near(f.volume(), volume);
    top["offset_mm"] = 4; set(top); near(path().resolved_origin.z, height - 6); near(f.volume(), volume);
    const auto edge = f.run("reference.list", {{"kind", "edge"}, {"owner", box}}).at("items")[0];
    f.reject("sweep2d.set", {{"container", feature.id}, {"path_plane", {{"owner", box}, {"key", edge.at("key")}}}}, "sweep_rejected");
    f.run("save"); const auto saved = document::PartDocument::load(directory / "sweep-original-plane.prtz");
    require(saved.history == f.state().session.document().history, "Original path plane lost source identity or Body frame on reload");
}
}
int main(int argc,char** argv) {
    try {
        const auto root = fs::canonical(fs::temp_directory_path());
        const auto directory = root / ("zima-sweep-commands-" + kernel::make_stable_id());
        require(fs::create_directory(directory), "Cannot create fixture directory");
        kernel::OcctKernel kernel;
        if(argc==2&&std::string_view(argv[1])=="--route-conversion") {
            verify_trajectory_conversion(kernel,directory);
            verify_helical_curve_conversion(kernel,directory);
            verify_planar_point_route(kernel,directory);
            require(directory.parent_path()==root,"Unexpected cleanup path");fs::remove_all(directory);
            std::cout<<"3D/Helical whole-route Point conversion, native reopen and Undo/Redo passed\n";
            return 0;
        }
        for(bool thin:{true,false})verify_rounded_sweep_replay(kernel,directory,thin);
        for (const auto kind : {document::FeatureKind::Sweep2D, document::FeatureKind::Sweep3D, document::FeatureKind::HelicalSweep}) verify_sweep_commands(kernel, directory, kind);
        for(const auto kind:{document::FeatureKind::Sweep2D,document::FeatureKind::Sweep3D,document::FeatureKind::HelicalSweep})verify_sweep_references(kernel,directory,kind);
        verify_creation(kernel, directory);
        verify_trajectory_conversion(kernel, directory);
        verify_release_trajectory_points(kernel, directory);
        verify_helical_curve_conversion(kernel, directory);
        verify_helical_endpoint_with_cap(kernel,directory);
        verify_creation_profiles(kernel, directory);
        verify_planar_creation(kernel, directory);
        verify_planar_curved_creation(kernel, directory);
        verify_helical_source_frames();
        verify_helical_guide_redraw(kernel,directory);
        verify_helical_creation(kernel, directory);
        verify_path_plane(kernel, directory);
        verify_original_path_plane(kernel, directory);
        for (const auto kind : {document::FeatureKind::Sweep2D, document::FeatureKind::Sweep3D}) verify_profile_management(kernel, directory, kind);
        require(directory.parent_path() == root, "Unexpected cleanup path"); fs::remove_all(directory);
        std::cout << "Sweep commands: independent volumes, native profiles, ownership, locks, atomic errors and Undo/Redo passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
