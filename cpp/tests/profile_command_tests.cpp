#include "profile_command_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <chrono>
#include <iostream>
#include <numbers>
#include <cmath>
#include <algorithm>
#include <set>
#include <source_location>
using namespace zima;
using commands::Json;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double actual,double expected,const std::source_location location=std::source_location::current()) {
    if(!std::isfinite(actual)||std::abs(actual-expected)>1e-5)throw std::runtime_error(
        std::string(location.function_name())+":"+std::to_string(location.line())+": Expected "+std::to_string(expected)+", got "+std::to_string(actual));
}
double exact_volume(const kernel::OcctKernel& kernel,kernel::BodyResult body) {
    kernel.ensure_body_properties(body);return body.volume;
}
struct Fixture {
    workspace::Workspace live;const kernel::OcctKernel& kernel;fs::path directory;command_host::Interaction interaction;command_host::Host host;
    Fixture(const kernel::OcctKernel& kernel,fs::path directory):kernel(kernel),directory(std::move(directory)),host(live,kernel,this->directory,options()){}
    command_host::Options options(){command_host::Options o;o.settings=[]{return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};o.interaction=[this]{return interaction;};return o;}
    Json run(const char* command,Json args=Json::object()){
        const auto r=host.execute({{"command",command},{"arguments",std::move(args)}});
        if(!r.ok)throw std::runtime_error((live.open_part(live.active_document_id())?part().session.document().name:live.active_document_id())+" "+std::string(command)+": "+r.code+": "+r.message);return r.data;
    }
    workspace::PartState& part(){return *live.open_part(live.active_document_id());}
    const document::PartDocument& doc(){return part().session.document();}
    Json create_feature(const std::string& sketch,document::FeatureParameters parameters={},Json extra=Json::object()){
        auto values=zima::test::public_feature_parameters(parameters);values.erase("sketch_id");
        extra["sketch"]=sketch;extra["parameters"]=std::move(values);
        return run("feature.create",std::move(extra));
    }
    template<class Edit> Json set_feature(const std::string& id,Edit edit,Json extra=Json::object()){
        auto values=zima::test::public_feature_parameters(doc().find_container(id)->feature);edit(values);
        extra["container"]=id;extra["parameters"]=std::move(values);return run("feature.set",std::move(extra));
    }
    template<class Edit> void reject_feature(const std::string& id,Edit edit,const char* code,Json extra=Json::object()){
        auto values=zima::test::public_feature_parameters(doc().find_container(id)->feature);edit(values);
        extra["container"]=id;extra["parameters"]=std::move(values);reject("feature.set",std::move(extra),code);
    }
    void reject(const char* command,Json args,const char* code){
        const auto before=doc();const auto revision=part().session.revision();const auto* cache=part().session.calculated_boundaries().data();
        const auto input=args.dump();
        const auto r=host.execute({{"command",command},{"arguments",std::move(args)}});
        if(r.ok||r.code!=code)throw std::runtime_error(std::string(command)+" "+input+" expected "+code+", got "+r.code+": "+r.message);
        require(doc().history==before.history&&doc().history_order==before.history_order&&doc().history_cursor==before.history_cursor&&
            doc().body_history==before.body_history&&doc().constructions==before.constructions&&doc().sketches.size()==before.sketches.size()&&
            part().session.revision()==revision&&part().session.calculated_boundaries().data()==cache&&!host.change(),"Rejected profile changed document/history/cache");
        for(std::size_t i=0;i<before.sketches.size();++i)require(before.sketches[i].serialized()==doc().sketches[i].serialized(),"Rejected profile changed owned Sketch");
    }
    std::string sketch(){return run("sketch.create",{{"name","Profil"},{"plane","XY"}}).at("sketch").get<std::string>();}
    std::string line(const std::string& sketch,double x1,double y1,double x2,double y2){return run("sketch.segment.create",{{"sketch",sketch},{"first",{x1,y1}},{"second",{x2,y2}},{"snap_mm",0.000001}}).at("geometry").get<std::string>();}
    std::string rectangle(double x,double y,double width,double height){const auto id=sketch();line(id,x,y,x+width,y);line(id,x+width,y,x+width,y+height);line(id,x+width,y+height,x,y+height);line(id,x,y+height,x,y);return id;}
    Json stock(double x,double y,double z) {
        const auto profile=rectangle(-x/2,-y/2,x,y);
        document::FeatureParameters p;p.symmetric=true;p.sides[0].length=z/2;return create_feature(profile,p);
    }
    double volume(){
        require(!part().session.calculated_boundaries().empty(),"Missing calculated body");
        auto measured=part().session.calculated_boundaries().back();
        kernel.ensure_body_properties(measured);return measured.volume;
    }
};
void retired_profile_commands(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory);
    for(const auto* prefix:{"extrusion","revolution"})for(const auto* action:{"create","get","set","reference.set","sketch.edit"}) {
        const auto result=f.host.execute({{"command",std::string(prefix)+"."+action},{"arguments",Json::object()}});
        require(!result.ok&&result.code=="unknown_command","Retired ordinary profile command remains registered");
    }
}
void imported_datums(const fs::path& path,const fs::path& directory,bool large_probe=false) {
    using document::FeatureType;
    for(const auto [type,profile]:std::array<std::pair<FeatureType,int>,6>{{
            {FeatureType::Point,0},{FeatureType::Axis,0},{FeatureType::Plane,0},
            {FeatureType::Sketch,0},{FeatureType::Sketch,1},{FeatureType::Sketch,2}}}) for(const bool attached:{false,true}) {
        if(large_probe && !(profile==0&&(type==FeatureType::Point||type==FeatureType::Sketch)))continue;
        kernel::OcctKernel cold;
        Fixture f(cold,directory);
        std::vector<kernel::BodyResult> saved;
        auto native=document::PartDocument::load(path,&saved);
        const auto imported=std::ranges::find_if(native.history,[](const auto& value){return value.feature_kind==document::FeatureKind::ImportedStep;});
        require(imported!=native.history.end()&&!saved.empty(),"Datum fixture has no imported native body");
        const auto* owner=native.body_owner_for_object(imported->id);
        require(owner,"Imported fixture has no Body owner");const auto body_id=owner->scope.id;
        auto graph=native.body_history;graph.activate(body_id);native.set_body_history(std::move(graph));
        const auto before=saved.back().body_boundaries.at(body_id).back();
        const auto document_id=native.document_id;
        f.live.add_part(std::move(native),std::move(saved));f.live.activate(document_id);
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
        if(profile) {
            static_cast<void>(sketch.add_rectangle(0,0,10,5));
            if(profile==1)sketch.segments.erase(sketch.segments.begin()+1,sketch.segments.end());
        }
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.type=type;feature.placement.x=2;feature.placement.y=3;feature.placement.z=4;
        if(attached) {
            const auto& faces=before.mesh.original_references.triangle_references;
            const auto face=std::ranges::find_if(faces,[](const auto& value) {
                return value.surface&&value.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
            });
            require(face!=faces.end(),"Imported datum fixture has no exact planar support");
            feature.placement.references={document::ConstructionReference{
                {},face->owner_id,face->semantic_key,3.,true,"front",true}};
        }
        sketch.owner_container_id=feature.id;
        const auto started=std::chrono::steady_clock::now();
        workspace::commit_profile(f.live,cold,document_id,feature,workspace::ProfileEditMode::Create,sketch);
        std::cout<<"Cold imported datum type="<<int(type)<<" profile="<<profile<<" attached="<<attached<<" OK_ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
        const auto& after=f.part().session.calculated_boundaries().back().body_boundaries.at(body_id).back();
        std::cout<<"Datum material equality: volume="<<(after.volume==before.volume)
            <<" area="<<(after.surface_area==before.surface_area)<<" shape="<<(after.kernel_shape==before.kernel_shape)
            <<" vertices="<<(after.mesh.vertices==before.mesh.vertices)<<" triangles="<<(after.mesh.triangles==before.mesh.triangles)
            <<" properties="<<(after.physical_properties_current==before.physical_properties_current)<<std::endl;
        require(after.volume==before.volume&&after.surface_area==before.surface_area&&after.kernel_shape==before.kernel_shape&&
            after.mesh.vertices==before.mesh.vertices&&after.mesh.triangles==before.mesh.triangles&&
            after.physical_properties_current==before.physical_properties_current,"Datum recalculated or changed imported material");
        auto normalized=after;normalized.mesh=before.mesh;normalized.source_fingerprint=before.source_fingerprint;
        normalized.calculation_provenance=before.calculation_provenance;
        require(document::serialize_body_result(normalized)==document::serialize_body_result(before),"Datum changed imported physical properties or native topology");
        const auto revision=f.part().session.revision();const auto* cache=f.part().session.calculated_boundaries().data();
        const auto committed=*f.doc().find_container(feature.id);
        const auto owned=*std::ranges::find(f.doc().sketches,sketch.id,&sketcher::Sketch::id);
        workspace::commit_profile(f.live,cold,document_id,committed,workspace::ProfileEditMode::Replace,owned);
        require(f.part().session.revision()==revision&&f.part().session.calculated_boundaries().data()==cache,"Unchanged datum OK calculated or created Undo");
        f.run("undo");require(!f.doc().find_container(feature.id),"Datum Undo retained its definition");f.run("redo");
        if(large_probe)continue;
        const auto output=directory/("datum-"+std::to_string(int(type))+"-"+std::to_string(profile)+".prtz");
        f.doc().save(output,f.part().session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened_cache;const auto reopened=document::PartDocument::load(output,&reopened_cache);
        require(reopened.find_container(feature.id)&&*reopened.find_container(feature.id)==committed&&
            reopened_cache.back().body_boundaries.at(body_id).back().volume==before.volume,"Datum native reopening lost definition or imported body");
        if(type==FeatureType::Plane) {
            auto profile_sketch=sketcher::Sketch::create_default();profile_sketch.plane_auto=false;
            static_cast<void>(profile_sketch.add_rectangle(8,1,14,3));
            auto material=document::PartDocument::create_feature_container(profile_sketch.id);
            material.feature.sides[0].length=5;profile_sketch.owner_container_id=material.id;
            workspace::commit_profile(f.live,cold,document_id,material,workspace::ProfileEditMode::Create,profile_sketch);
            const auto& incremental=f.part().session.calculated_boundaries().back().body_boundaries.at(body_id).back();
            kernel::OcctKernel fresh;
            const auto rebuilt=fresh.evaluate_history(f.doc().kernel_operations());
            const auto& expected=rebuilt.back().body_boundaries.at(body_id).back();
            auto measured_actual=incremental,measured_expected=expected;
            cold.ensure_body_properties(measured_actual);fresh.ensure_body_properties(measured_expected);
            // Incremental and complete evaluation may compact source vertices
            // differently. Compare oriented triangles by exact source identity
            // and coordinates before normalizing those storage arrays below.
            const auto source_triangles=[](const kernel::ViewerReferenceGeometry& geometry) {
                using Identity=std::tuple<std::string,std::string,std::string>;
                std::map<Identity,std::vector<std::array<double,9>>> result;
                for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
                    const auto& ref=geometry.triangle_references[i];
                    std::array<std::array<double,3>,3> vertices;
                    for(int j=0;j<3;++j) {
                        const auto& p=geometry.vertices.at(geometry.triangles.at(3*i+j));
                        vertices[j]={p.x,p.y,p.z};
                    }
                    const auto start=std::min_element(vertices.begin(),vertices.end())-vertices.begin();
                    std::array<double,9> oriented;
                    for(int j=0;j<3;++j)for(int c=0;c<3;++c)oriented[j*3+c]=vertices[(start+j)%3][c];
                    result[{ref.instance_path,ref.owner_id,ref.semantic_key}].push_back(oriented);
                }
                for(auto& [identity,triangles]:result)std::ranges::sort(triangles);
                return result;
            };
            require(source_triangles(incremental.mesh.original_references)==source_triangles(expected.mesh.original_references),
                "Material after a cold datum changed original oriented reference geometry");
            near(measured_actual.volume,6040);near(measured_expected.volume,6040);
            auto actual_packet=document::serialize_body_result(measured_actual);
            auto expected_packet=document::serialize_body_result(measured_expected);
            for(auto* packet:{&actual_packet,&expected_packet}) {
                packet->erase("incremental_history");packet->erase("measurement_sources");
                auto& originals=packet->at("original_references");
                originals.erase("vertices_binary");originals.erase("triangles_binary");
                for(auto& reference:originals.at("references"))reference.erase("measured_area");
            }
            if(actual_packet!=expected_packet) {
                std::cerr<<"Datum continuation material: shape="<<(incremental.kernel_shape==expected.kernel_shape)
                    <<" vertices="<<(incremental.mesh.vertices==expected.mesh.vertices)
                    <<" triangles="<<(incremental.mesh.triangles==expected.mesh.triangles)
                    <<" faces="<<(incremental.mesh.triangle_references==expected.mesh.triangle_references)
                    <<" measured_volumes="<<exact_volume(cold,incremental)<<','<<exact_volume(fresh,expected)<<std::endl;
                for(const auto& difference:Json::diff(actual_packet,expected_packet)) {
                    std::cerr<<difference.at("op")<<' '<<difference.at("path");
                    if(difference.contains("value")) {
                        const auto value=difference.at("value").dump();
                        std::cerr<<" value="<<(value.size()<300?value:"["+std::to_string(value.size())+" bytes]");
                    }
                    std::cerr<<std::endl;
                }
            }
            require(actual_packet==expected_packet,
                "Material operation after a cold datum reused incomplete OCCT ancestry");
        }
    }
    kernel::OcctKernel cold;Fixture f(cold,directory);
    f.run("open",{{"path",path.generic_string()}});
    const auto expected=document::serialize_body_result(f.part().session.calculated_boundaries().back());
    for(const auto* kind:{"point","axis","plane","curve3d"}) {
        Json arguments={{"kind",kind},{"name",kind}};
        if(std::string_view(kind)=="curve3d")arguments["points"]=Json::array({
            {{"values",{{"x",0}}}},{{"values",{{"x",10}}}},{{"values",{{"x",10},{"y",10},{"z",5}}}}});
        const auto started=std::chrono::steady_clock::now();const auto made=f.run("construction.create",arguments);
        std::cout<<"Imported construction kind="<<kind<<" OK_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
        require(document::serialize_body_result(f.part().session.calculated_boundaries().back())==expected,
            "Independent construction recalculated imported body");
        const auto revision=f.part().session.revision();
        f.run("construction.set",{{"construction",made.at("construction")},{"name",kind}});
        require(f.part().session.revision()==revision,"Unchanged construction OK created Undo");
        f.run("undo");f.run("redo");
    }
}
void surfaces(const kernel::OcctKernel& kernel,fs::path directory) {
    for(const bool revolve:{false,true}) {
        Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name",revolve?"surface-cli-revolve":"surface-cli-extrude"}});
        const auto sketch=f.sketch();f.line(sketch,5,0,5,10);
        document::FeatureParameters parameters;parameters.result_type=document::ProfileResultType::Surface;
        if(revolve){const auto axis=f.line(sketch,0,0,0,10);f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});parameters.axis_segment_id=axis;parameters.sides[0].operation=document::FeatureSideOperation::Revolution;}
        const auto made=f.create_feature(sketch,parameters);const auto id=made.at("container").get<std::string>();near(f.volume(),0);
        require(made.at("parameters").at("result_type")=="surface"&&f.doc().find_container(id)->is_surface_result(),"CLI lost surface result type");
        f.reject("feature.set",{{"container",id},{"combine","subtract"}},"invalid_arguments");
        f.set_feature(id,[](auto& p){p["result_type"]="thin";p["thin_thickness"]=1;});require(f.volume()>0,"Surface to Thin did not produce material");
        f.run("undo");near(f.volume(),0);f.run("redo");require(f.volume()>0,"Surface type Redo did not restore Thin");
        f.set_feature(id,[](auto& p){p["result_type"]="surface";});near(f.volume(),0);f.run("save");
    }
    Fixture f(kernel,directory);
    f.run("new",{{"type","part"},{"name","planar-surface-command"}});
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(-10,-5,10,5));
    const auto circle=sketch.add_circle(0,0,2);
    static_cast<void>(sketch.add_rectangle(20,-2,25,2));
    sketch.plane_offset=7;
    auto surface=document::PartDocument::create_feature_container(sketch.id);
    surface.name="Planar surface";surface.feature.automatic_name=surface.name;
    surface.feature.result_type=document::ProfileResultType::Surface;
    surface.feature.profile_plane_offset=sketch.plane_offset;
    for(auto& side:surface.feature.sides)
        side.operation=document::FeatureSideOperation::None;
    sketch.owner_container_id=surface.id;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,surface,
        workspace::ProfileEditMode::Create,sketch);
    const auto id=surface.id;
    const auto area=[&] {
        auto measured=f.part().session.calculated_boundaries().back();
        kernel.ensure_body_properties(measured);return measured.surface_area;
    };
    near(f.volume(),0);
    near(area(),220-4*std::numbers::pi);
    f.run("undo");
    require(!f.doc().find_container(id)&&f.doc().sketches.empty(),
        "Planar surface Undo retained its owned Sketch or feature");
    f.run("redo");
    near(area(),220-4*std::numbers::pi);
    auto edited=*f.doc().find_container(id);
    auto draft=*std::ranges::find(f.doc().sketches,edited.feature.sketch_id,
        &sketcher::Sketch::id);
    edited.feature.profile_plane_offset=3;draft.plane_offset=3;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,edited,
        workspace::ProfileEditMode::Replace,draft);
    const auto& axes=f.part().session.calculated_boundaries().back().mesh
        .original_references.axes;
    const auto axis=std::ranges::find_if(axes,[&](const auto& value) {
        return value.reference.owner_id==id&&
            value.reference.semantic_key=="axis:circle:"+circle;
    });
    require(axis!=axes.end()&&std::abs(axis->point.z-3)<1e-8,
        "Planar surface offset did not move its circle axis");
    const auto revision=f.part().session.revision();
    const auto* cache=f.part().session.calculated_boundaries().data();
    const auto current=*f.doc().find_container(id);
    const auto current_sketch=*std::ranges::find(f.doc().sketches,
        current.feature.sketch_id,&sketcher::Sketch::id);
    workspace::commit_profile(f.live,kernel,f.doc().document_id,current,
        workspace::ProfileEditMode::Replace,current_sketch);
    require(f.part().session.revision()==revision&&
            f.part().session.calculated_boundaries().data()==cache,
        "Unchanged planar surface recalculated or created an Undo step");
    f.run("save");std::vector<kernel::BodyResult> calculated;
    const auto reopened=document::PartDocument::load(
        directory/"planar-surface-command.prtz",&calculated);
    require(reopened.find_container(id)&&
            reopened.find_container(id)->feature.planar_surface()&&
            reopened.find_container(id)->feature.profile_plane_offset==3,
        "Planar surface native reopen lost its command definition");
    auto measured=calculated.back();kernel.ensure_body_properties(measured);
    near(measured.surface_area,220-4*std::numbers::pi);
    f.run("undo");
    require(f.doc().find_container(id)->feature.profile_plane_offset==7,
        "Planar surface edit Undo lost its previous offset");
    f.run("redo");
    require(f.doc().find_container(id)->feature.profile_plane_offset==3,
        "Planar surface edit Redo lost its changed offset");
}

// A shared edge is a valid multi-solid result, not a failed extrusion.
void touching_features(const kernel::OcctKernel& kernel,fs::path directory) {
    int index=0;
    for(const auto xy: {std::array<double,2>{0,0},{10,0},{10,10}}) {
        Fixture f(kernel,directory);
        const auto name="feature-contact-"+std::to_string(++index);
        f.run("new",{{"type","part"},{"name",name}});
        const auto create=[&](double x,double y,bool reverse) {
            auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
            static_cast<void>(sketch.add_rectangle(x,y,x+10,y+10));
            auto value=document::PartDocument::create_feature_container(sketch.id);
            sketch.owner_container_id=value.id;
            value.feature.sides[0].operation=reverse?document::FeatureSideOperation::None:document::FeatureSideOperation::Extrusion;
            value.feature.sides[1].operation=reverse?document::FeatureSideOperation::Extrusion:document::FeatureSideOperation::None;
            value.feature.sides[0].length=value.feature.sides[1].length=10;
            workspace::commit_profile(f.live,kernel,f.doc().document_id,value,workspace::ProfileEditMode::Create,sketch);
            return value.id;
        };
        create(0,0,false);near(f.volume(),1000);
        const auto id=create(xy[0],xy[1],true);near(f.volume(),2000);
        require(f.part().session.calculated_boundaries().back().calculation_errors.empty(),"Touching Feature has a failed calculation");
        f.run("undo");near(f.volume(),1000);f.run("redo");near(f.volume(),2000);
        f.run("save");std::vector<kernel::BodyResult> bodies;
        const auto reopened=document::PartDocument::load(directory/(name+".prtz"),&bodies);
        require(reopened.find_container(id)!=nullptr,"Touching Feature lost its native definition");
        near(exact_volume(kernel,bodies.back()),2000);
        near(exact_volume(kernel,kernel.evaluate_history(reopened.kernel_operations()).back()),2000);
    }
}
void drafted_feature(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","drafted-feature"}});
    const auto sketch=f.rectangle(-50,-25,100,50);
    auto value=workspace::profile_from_sketch(f.doc(),sketch,document::FeatureKind::Feature);
    const auto id=value.id;value.feature.sides[0].length=20;value.feature.sides[0].draft_angle_degrees=5;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,value,workspace::ProfileEditMode::TransformSketch);
    const double h=20,t=std::tan(5*std::numbers::pi/180.),expected=5000*h-150*t*h*h+4*t*t*h*h*h/3.;
    near(f.volume(),expected);
    const auto revision=f.part().session.revision();const auto* cache=f.part().session.calculated_boundaries().data();
    value=*f.doc().find_container(id);
    workspace::commit_profile(f.live,kernel,f.doc().document_id,value,workspace::ProfileEditMode::Replace);
    require(f.part().session.revision()==revision&&cache==f.part().session.calculated_boundaries().data(),"Unchanged draft recalculated or created Undo");
    value.feature.sides[0].draft_angle_degrees=60;const auto before=f.doc().serialized();bool rejected=false;
    try{workspace::commit_profile(f.live,kernel,f.doc().document_id,value,workspace::ProfileEditMode::Replace);}catch(const std::exception&){rejected=true;}
    require(rejected&&before==f.doc().serialized()&&f.part().session.revision()==revision&&cache==f.part().session.calculated_boundaries().data(),"Collapsed draft changed live history or cache");
    value=*f.doc().find_container(id);value.feature.sides[0].draft_angle_degrees=0;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,value,workspace::ProfileEditMode::Replace);near(f.volume(),100000);
    f.run("undo");near(f.volume(),expected);f.run("redo");near(f.volume(),100000);f.run("undo");
    f.run("save");std::vector<kernel::BodyResult> calculated;
    const auto reopened=document::PartDocument::load(directory/"drafted-feature.prtz",&calculated);
    near(reopened.find_container(id)->feature.sides[0].draft_angle_degrees,5);near(exact_volume(kernel,calculated.back()),expected);
    near(exact_volume(kernel,kernel.evaluate_history(reopened.kernel_operations()).back()),expected);
}
void unified_feature(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);
    f.run("new",{{"type","part"},{"name","unified-feature-transaction"}});
    const auto upper=f.run("construction.create",{{"kind","plane"},{"name","Feature end"},{"base_plane","xy"},{"offset_mm",7}});
    const auto sketch=f.rectangle(5,0,10,8);
    const auto axis=f.line(sketch,0,0,0,8);
    f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});
    auto value=workspace::profile_from_sketch(f.doc(),sketch,document::FeatureKind::Feature);
    const auto id=value.id, feature_id=value.feature_id;
    const auto source=*f.doc().find_container(id);
    value.feature.sides[0].length=20;
    value.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
    value.feature.sides[1].length=7;
    const auto commit=[&](document::HistoryContainer draft,workspace::ProfileEditMode mode=workspace::ProfileEditMode::Replace) {
        workspace::commit_profile(f.live,kernel,f.doc().document_id,std::move(draft),mode);
    };
    commit(value,workspace::ProfileEditMode::TransformSketch);
    near(f.volume(),2160);
    f.run("undo");require(*f.doc().find_container(id)==source,"Feature Undo did not restore standalone Sketch");
    f.run("redo");near(f.volume(),2160);
    value=*f.doc().find_container(id);
    value.feature.symmetric=true;
    commit(value);near(f.volume(),3200);
    require(f.doc().find_container(id)->feature.sides[1].length==7,"Feature symmetry destroyed independent side settings");
    value=*f.doc().find_container(id);
    value.feature.symmetric=false;
    value.feature.sides[1].operation=document::FeatureSideOperation::None;
    commit(value);near(f.volume(),1600);
    f.run("undo");near(f.volume(),3200);f.run("redo");near(f.volume(),1600);
    value=*f.doc().find_container(id);
    value.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
    value.feature.sides[0].angle_degrees=90;
    commit(value);near(f.volume(),400*std::numbers::pi);
    require(f.doc().find_container(id)->feature.axis_segment_id==axis && f.doc().find_container(id)->feature_id==feature_id,
        "Feature changed identity or failed to select first construction axis");
    require(std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id)->geometry_visible_in_3d(axis),
        "Switching a Feature to rotation did not expose its selected Sketch axis in 3D");
    const auto before=f.doc().serialized();const auto revision=f.part().session.revision();
    const auto* cache=f.part().session.calculated_boundaries().data();
    value=*f.doc().find_container(id);value.feature.sides[0].angle_degrees=0;
    bool rejected=false;
    try {commit(value);}catch(const workspace::ProfileOperationError&){rejected=true;}
    require(rejected && f.doc().serialized()==before && f.part().session.revision()==revision &&
        f.part().session.calculated_boundaries().data()==cache,"Invalid Feature transaction changed live state");
    auto draft=*std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id);
    workspace::commit_profile(f.live,kernel,f.doc().document_id,*f.doc().find_container(id),workspace::ProfileEditMode::Replace,draft);
    require(f.part().session.revision()==revision && f.part().session.calculated_boundaries().data()==cache,
        "Unchanged Feature properties recalculated or created an Undo step");
    for(auto& point:draft.points)point.y*=2;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,*f.doc().find_container(id),workspace::ProfileEditMode::Replace,draft);
    near(f.volume(),800*std::numbers::pi);
    f.run("undo");near(f.volume(),400*std::numbers::pi);f.run("redo");
    f.run("save");std::vector<kernel::BodyResult> saved;
    const auto reopened=document::PartDocument::load(directory/"unified-feature-transaction.prtz",&saved);
    require(*reopened.find_container(id)==*f.doc().find_container(id),"Feature transaction lost native fields");
    near(exact_volume(kernel,saved.back()),800*std::numbers::pi);

    // A kernel-level profile failure must leave the transaction just as intact
    // as a parameter validation failure, including its owned Sketch.
    const auto valid_document=f.doc().serialized();const auto valid_revision=f.part().session.revision();
    auto open_profile=*std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id);
    open_profile.segments.erase(open_profile.segments.begin());
    rejected=false;
    try {workspace::commit_profile(f.live,kernel,f.doc().document_id,*f.doc().find_container(id),workspace::ProfileEditMode::Replace,open_profile);}
    catch(const std::exception&){rejected=true;}
    require(rejected && f.doc().serialized()==valid_document && f.part().session.revision()==valid_revision,
        "Failed Feature calculation committed partial history or Sketch data");

    value=*f.doc().find_container(id);
    value.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
    value.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
    document::ExtrusionParameters::EndTarget target;
    target.reference.owner_id=upper.at("entity").get<std::string>();
    target.reference.semantic_key="plane";
    value.feature.sides[0].targets={target};
    commit(value);near(f.volume(),1120);
    f.run("construction.set",{{"construction",upper.at("construction")},{"offset_mm",9}});
    near(f.volume(),1120);f.run("regenerate");near(f.volume(),1440);
    near(f.doc().find_container(id)->feature.sides[0].targets.front().fallback_origin.z,9);
    f.run("undo");f.run("redo");near(f.volume(),1440);
    value=*f.doc().find_container(id);value.feature.symmetric=true;
    commit(value);near(f.volume(),2880);
    f.run("undo");near(f.volume(),1440);f.run("redo");near(f.volume(),2880);

    // Creation from a transient owned Sketch uses the same atomic transaction.
    draft=*std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id);
    f.run("new",{{"type","part"},{"name","unified-feature-created"}});
    const auto opposite=f.run("construction.create",{{"kind","plane"},{"name","Opposite rotation end"},{"base_plane","yz"},{"values",{{"rotation_z",180}}}});
    auto created=document::PartDocument::create_feature_container(draft.id);
    draft.owner_container_id=created.id;
    created.feature.sides[0].length=2;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,created,workspace::ProfileEditMode::Create,draft);
    near(f.volume(),320);
    require(f.doc().find_container(created.id)!=nullptr && f.doc().sketches.size()==1,"Feature creation did not commit its owned Sketch");
    f.run("undo");require(!f.doc().find_container(created.id) && f.doc().sketches.empty(),"Feature creation Undo left a pending Sketch");
    f.run("redo");near(f.volume(),320);

    // No-operation Feature keeps an unfinished Sketch and the same history
    // transaction. Adding the profile later must not replace its identity.
    auto empty=draft;empty.points.clear();empty.segments.clear();
    auto datum=*f.doc().find_container(created.id);
    datum.feature.sides[0].operation=document::FeatureSideOperation::None;
    datum.feature.origin_centerline=true;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,datum,workspace::ProfileEditMode::Replace,empty);
    near(f.volume(),0);
    f.run("undo");near(f.volume(),320);f.run("redo");near(f.volume(),0);
    workspace::commit_profile(f.live,kernel,f.doc().document_id,created,workspace::ProfileEditMode::Replace,draft);
    near(f.volume(),320);

    // Rotation Up To uses an original datum containing the authored axis.
    auto limited=*f.doc().find_container(created.id);
    limited.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
    limited.feature.sides[0].rotation_extent=document::FeatureRotationExtent::UpTo;
    document::ExtrusionParameters::EndTarget end;
    end.reference={f.doc().document_id+":origin","origin:plane:yz",{}};
    limited.feature.sides[0].targets={end};
    // End rotates into the positive Sketch-normal half-space. The +X
    // target normal therefore requires 270 degrees, not the shorter 90.
    commit(limited);near(f.volume(),2400*std::numbers::pi);
    require(!f.doc().feature_preview_edges(*f.doc().find_container(created.id)).empty(),"Rotation limit has no analytical preview");
    limited=*f.doc().find_container(created.id);limited.feature.symmetric=true;
    const auto directed=f.doc().serialized();
    rejected=false;try{commit(limited);}catch(const std::exception&){rejected=true;}
    require(rejected&&f.doc().serialized()==directed,"Symmetric 270-degree limits were shortened or committed");
    // A separate datum at the same zero-offset plane retains the opposite
    // normal. This target requires 90 degrees on End and permits symmetry.
    limited=*f.doc().find_container(created.id);
    limited.feature.sides[0].targets.front().reference={opposite.at("entity").get<std::string>(),"plane",{}};
    commit(limited);near(f.volume(),800*std::numbers::pi);
    limited=*f.doc().find_container(created.id);limited.feature.symmetric=true;
    commit(limited);near(f.volume(),1600*std::numbers::pi);
    f.run("undo");near(f.volume(),800*std::numbers::pi);f.run("redo");near(f.volume(),1600*std::numbers::pi);
    limited=*f.doc().find_container(created.id);
    limited.feature.sides[0].targets.front().reference={f.doc().document_id+":origin","origin:plane:xz",{}};
    const auto valid=f.doc().serialized();
    rejected=false;try{commit(limited);}catch(const std::exception&){rejected=true;}
    require(rejected&&f.doc().serialized()==valid,"Invalid rotation limit changed committed state");
}

void front_reference() {
    document::ConstructionReference stale, front, top;
    stale.owner_id="obsolete";stale.orientation_only=true;stale.supports_offset=true;
    front.owner_id="origin";front.semantic_key="origin:plane:xy";front.supports_offset=true;front.offset=12;
    top.owner_id="origin";top.semantic_key="origin:plane:yz";top.supports_offset=true;
    std::vector<document::ConstructionReference> references{stale,front,top};
    workspace::normalize_owned_profile_front_references(references);
    require(references.size()==3 && references[0]==stale &&
        references[1].orientation_role=="front" && references[1].offset==12 &&
        references[2].orientation_role=="top" && !references[2].orientation_only,
        "Profile normalization discarded a stored reference or changed FRONT/TOP order");
}
void directed_rotation_targets(const kernel::OcctKernel& kernel,const fs::path& directory) {
    for(bool reversed_axis:{false,true})for(std::size_t side:{0u,1u})for(bool opposite_target:{false,true}) {
        Fixture f(kernel,directory);
        const auto name="directed-rotation-"+std::to_string(reversed_axis)+std::to_string(side)+std::to_string(opposite_target);
        f.run("new",{{"type","part"},{"name",name}});
        const auto target=f.run("construction.create",{{"kind","plane"},{"name","Rotation end"},{"base_plane","yz"},
            {"offset_mm",0.0},{"values",{{"rotation_z",opposite_target?180:0}}}});
        const auto sketch=f.rectangle(5,0,10,8);
        const auto axis=f.line(sketch,0,reversed_axis?10:-2,0,reversed_axis?-2:10);
        f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});
        auto value=workspace::profile_from_sketch(f.doc(),sketch,document::FeatureKind::Feature);
        for(auto& settings:value.feature.sides)settings.operation=document::FeatureSideOperation::None;
        auto& settings=value.feature.sides[side];settings.operation=document::FeatureSideOperation::Revolution;
        settings.rotation_extent=document::FeatureRotationExtent::UpTo;
        document::ExtrusionParameters::EndTarget end;
        end.reference={target.at("entity").get<std::string>(),"plane",{}};settings.targets={end};
        workspace::commit_profile(f.live,kernel,f.doc().document_id,value,workspace::ProfileEditMode::TransformSketch);
        const auto id=value.id;
        // Annular cylinder sector: pi*(15^2-5^2)*8*angle/360.
        // +X is 270 on End, 90 on Start; -X exchanges those angles.
        const double angle=(opposite_target==(side==0))?90:270;
        const double expected=std::numbers::pi*(15*15-5*5)*8*angle/360;
        const auto verify=[&] {
            near(f.volume(),expected);
            const auto& feature=*f.doc().find_container(id);
            require(feature.feature.axis_segment_id==axis,"Rotation limit changed the authored axis identity");
            const auto& saved_target=feature.feature.sides[side].targets.front();
            require(saved_target.reference==end.reference&&saved_target.kind==document::EndTargetKind::Plane,
                "Rotation limit lost its original oriented datum");
            near(saved_target.fallback_normal.x,opposite_target?-1:1);
            near(saved_target.fallback_normal.y,0);near(saved_target.fallback_normal.z,0);
            const auto operations=f.doc().kernel_operations();
            const auto& group=std::get<kernel::FeatureGroupRequest>(operations.back().primitive);
            require(group.children.size()==1,"Rotation limit produced another active side");
            near(std::get<kernel::RevolutionRequest>(group.children.front()).angle_degrees,angle);
            bool swept=false;
            for(const auto& edge:f.doc().feature_preview_edges(feature))if(edge.reference.semantic_key=="preview:sweep") {
                double sweep{};
                for(std::size_t i=1;i<edge.points.size();++i) {
                    const auto a=edge.points[i-1],b=edge.points[i];
                    sweep+=std::abs(std::atan2(a.x*b.z-a.z*b.x,a.x*b.x+a.z*b.z))*180/std::numbers::pi;
                }
                near(sweep,angle);swept=true;
            }
            require(swept,"Rotation limit has no measurable wire preview");
        };
        verify();const auto revision=f.part().session.revision();const auto* cache=f.part().session.calculated_boundaries().data();
        workspace::commit_profile(f.live,kernel,f.doc().document_id,*f.doc().find_container(id),workspace::ProfileEditMode::Replace);
        require(f.part().session.revision()==revision&&f.part().session.calculated_boundaries().data()==cache,
            "Unchanged rotation limit recalculated or inserted an Undo step");
        f.run("regenerate");verify();f.run("save");
        std::vector<kernel::BodyResult> persisted;
        const auto reopened=document::PartDocument::load(directory/(name+".prtz"),&persisted);
        require(reopened.find_container(id)->feature==f.doc().find_container(id)->feature,"Native rotation limit lost its side or target orientation");
        near(exact_volume(kernel,persisted.back()),expected);
        kernel::OcctKernel cold;near(exact_volume(cold,cold.evaluate_history(reopened.kernel_operations()).back()),expected);
        f.run("undo");f.run("redo");verify();
    }
}
void sheet_cut_methods(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","sheet-cut-methods"}});
    f.run("flat.create",{{"width_mm",40.},{"height_mm",30.},{"thickness_mm",1.}});
    const auto sketch=f.rectangle(5,5,6,4);
    const auto created=f.run("sheet_cut.create",{{"sketch",sketch},
        {"sheet_cut_clearance",true},{"extent","two_sides"},{"end_forward","through_all"},{"end_reverse","through_all"}});
    const auto id=created.at("container").get<std::string>();
    require(created.at("sheet_cut_clearance")==true,"Sheet Cut create lost profile-clearance mode");near(f.volume(),1176.);
    const auto clearance_operations=f.doc().kernel_operations();
    const auto clearance_fingerprint=kernel::history_fingerprint(clearance_operations,clearance_operations.size());
    const auto surface=f.run("sheet_cut.set",{{"container",id},{"sheet_cut_clearance",false}});
    require(surface.at("sheet_cut_clearance")==false,"Sheet Cut edit did not select surface mode");near(f.volume(),1176.);
    const auto surface_operations=f.doc().kernel_operations();
    require(clearance_fingerprint!=kernel::history_fingerprint(surface_operations,surface_operations.size()),
        "Sheet Cut calculation method did not invalidate its geometry fingerprint");
    f.run("undo");require(f.run("sheet_cut.get",{{"container",id}}).at("sheet_cut_clearance")==true,
        "Undo did not restore Sheet Cut profile-clearance mode");
    f.run("redo");require(f.run("sheet_cut.get",{{"container",id}}).at("sheet_cut_clearance")==false,
        "Redo did not restore Sheet Cut surface mode");
    f.reject("sheet_cut.set",{{"container",id},{"sheet_cut_clearance","invalid"}},"invalid_arguments");
    for(const bool clearance:{false,true}) {
        f.run("sheet_cut.set",{{"container",id},{"sheet_cut_clearance",clearance}});f.run("save");
        std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"sheet-cut-methods.prtz",&cache);
        require(reopened.find_container(id)->extrusion.sheet_cut_clearance==clearance,
            "Native Sheet Cut calculation method was lost on reopen");near(exact_volume(kernel,cache.back()),1176.);
    }
    const auto before_tolerance=f.doc().kernel_operations();
    const auto old_fingerprint=kernel::history_fingerprint(before_tolerance,before_tolerance.size());
    const auto changed=f.run("document.settings.set",{{"precision",{{"sheet_cut_tolerance",.0125}}}});
    require(changed.at("calculated")==true,"Changing Sheet Cut tolerance did not calculate the affected feature");
    const auto requested=f.doc().kernel_operations();
    const auto request=std::ranges::find(requested,id,&kernel::HistoryOperation::owner_id);
    require(request!=requested.end()&&std::get<kernel::ExtrusionRequest>(request->primitive).sheet_cut_tolerance==.0125&&
        old_fingerprint!=kernel::history_fingerprint(requested,requested.size()),
        "Document Sheet Cut tolerance did not reach the kernel request/cache fingerprint");
    const auto unchanged=f.run("document.settings.set",{{"precision",{{"sheet_cut_tolerance",.0125}}}});
    require(unchanged.at("changed")==false&&unchanged.at("calculated")==false,"Unchanged cut tolerance rebuilt the model");
    f.run("undo");require(std::stod(f.doc().document_precision.at("sheet_cut_tolerance"))==.05,"Tolerance Undo failed");
    f.run("redo");f.run("save");
    std::vector<kernel::BodyResult> tolerance_cache;
    const auto reopened=document::PartDocument::load(directory/"sheet-cut-methods.prtz",&tolerance_cache);
    require(std::stod(reopened.document_precision.at("sheet_cut_tolerance"))==.0125,"Native Part lost the Sheet Cut tolerance");
    near(exact_volume(kernel,tolerance_cache.back()),1176.);
}
void axis_model_presentation(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","axis-model-presentation"}});
    const auto sketch=f.rectangle(-5,-5,10,10);document::FeatureParameters p;p.type=document::FeatureType::Axis;
    const auto id=f.create_feature(sketch,p).at("container").get<std::string>();
    static_cast<void>(f.run("feature.get",{{"container",id}}));
    const auto encoded_geometry=[&] {
        auto rows=Json::array();for(const auto& body:f.part().session.calculated_boundaries())rows.push_back(document::serialize_body_result(body));
        return rows.dump();
    };
    const auto native_geometry=encoded_geometry();
    const auto* feature=f.doc().find_container(id);const auto shown=f.doc().feature_result_mesh(*feature);
    require(shown.axes.size()==1&&shown.original_references.axes.size()==1,
        "Feature Axis did not publish its authored 3D result");
    require(encoded_geometry()==native_geometry,
        "Feature Axis presentation changed calculated history or geometry");
    const auto drawing_sources=workspace::drawing_annotation_sources(&f.live,f.doc().document_id,{});
    require(std::ranges::any_of(drawing_sources,[&](const auto& source){return std::ranges::any_of(source.axes,[&](const auto& axis){return axis.reference.owner_id==id;});}),
        "Axis is unavailable to Drawing annotations");
    f.run("save");
    const auto reopened=document::PartDocument::load(directory/"axis-model-presentation.prtz");
    require(reopened.feature_result_mesh(*reopened.find_container(id)).axes.size()==1,
        "Feature Axis did not remain visible after native save/reopen");
    std::cout<<"Feature Axis CLI: permanent 3D result, no display parameter, exact native cache, Drawing sources and reopen passed\n";
}

void extrusion(const kernel::OcctKernel& kernel,fs::path directory){
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-extrusion"}});
    const auto sketch=f.rectangle(-5,-10,10,20);
    const auto source=*f.doc().find_container(f.doc().sketches.back().owner_container_id);
    const auto history_count=f.doc().history.size();
    document::FeatureParameters parameters;parameters.sides[0].length=5;
    const auto created=f.create_feature(sketch,parameters,{{"name","Vytažení CLI"}});
    const auto id=created.at("container").get<std::string>(),feature=created.at("feature").get<std::string>();
    require(id==source.id&&feature!=source.feature_id&&f.doc().history.size()==history_count,"Sketch conversion changed container or history position");
    require(f.doc().find_container(id)->container_origin==source.container_origin&&f.doc().find_container(id)->feature_parent_id==id,"Conversion lost native ancestry");
    require(created.at("sketch")==sketch&&created.at("parameters").at("profile_source")=="internal","Conversion lost owned profile");near(f.volume(),1000);
    require(created.at("parameters").at("sides")[0].at("operation")=="extrude","CLI returned obsolete operation spelling");
    f.reject_feature(id,[](auto& p){p["sides"][0]["operation"]="extrusion";},"invalid_arguments");
    f.reject("feature.set",{{"container",id},{"sheet_cut_clearance",true}},"invalid_arguments");
    const auto get_revision=f.part().session.revision();const auto* get_cache=f.part().session.calculated_boundaries().data();f.run("feature.get",{{"container",id}});
    require(f.part().session.revision()==get_revision&&f.part().session.calculated_boundaries().data()==get_cache&&!f.host.change(),"Profile query changed state");
    f.run("undo");require(*f.doc().find_container(id)==source,"Conversion Undo lost original Sketch container");f.run("redo");near(f.volume(),1000);require(f.doc().find_container(id)->feature_id==feature,"Conversion Redo changed feature identity");
    f.set_feature(id,[](auto& p){p["sides"][0]["length"]=10;});near(f.volume(),2000);f.run("undo");near(f.volume(),1000);f.run("redo");
    f.set_feature(id,[](auto& p){p["sides"][0]["length"]=3;p["sides"][1]["operation"]="extrude";p["sides"][1]["length"]=7;});near(f.volume(),2000);
    f.set_feature(id,[](auto& p){p["symmetric"]=true;p["sides"][0]["length"]=5;});near(f.volume(),2000);
    require(f.doc().find_container(id)->feature.effective_side(1).length==5&&f.doc().find_container(id)->feature.sides[1].length==7,"Symmetry changed independent Start settings");
    f.set_feature(id,[](auto& p){p["symmetric"]=false;p["sides"][0]["operation"]="none";p["sides"][1]["length"]=6;});near(f.volume(),1200);
    f.set_feature(id,[](auto& p){p["profile_plane_offset"]=2;},{{"placement",{{"x",3},{"rotation_z",90}}}});near(f.volume(),1200);
    require(std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id)->plane_offset==2,"Profile offset not synchronized to owned Sketch");
    for(const Json bad:{Json(-1),Json(0),Json(true),Json("4")})f.reject_feature(id,[&](auto& p){p["sides"][1]["length"]=bad;},"invalid_arguments",{{"name","partial"}});
    f.reject_feature(id,[](auto& p){p["sides"][1]["extrusion_extent"]="through_all";},"invalid_arguments");
    f.reject_feature(id,[](auto& p){p["sides"][1]["extrusion_extent"]="up_to";},"missing_reference");
    f.reject_feature(id,[](auto& p){p["sides"][1]["operation"]="wrong";},"invalid_arguments");
    f.reject("feature.create",{{"sketch",sketch}},"profile_owned");
    auto locked=f.doc();locked.find_container(id)->value_locks.insert("side1_length");locked.find_container(id)->value_locks.insert("profile_offset");
    f.part().session.commit(std::move(locked),f.part().session.calculated_boundaries());
    f.reject_feature(id,[](auto& p){p["sides"][1]["length"]=8;},"value_locked");
    f.reject_feature(id,[](auto& p){p["profile_plane_offset"]=8;},"value_locked");
    f.interaction.editing=true;f.reject("feature.set",{{"container",id},{"name","blocked"}},"editing_in_progress");f.interaction={};
    f.run("body.activate");f.reject("feature.set",{{"container",id},{"name","blocked"}},"inactive_body");f.run("body.activate",{{"body",created.at("body")}});
    f.run("save");std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"profile-extrusion.prtz",&cache);
    require(*reopened.find_container(id)==*f.doc().find_container(id),"Native profile parameters or identities lost");near(exact_volume(kernel,cache.back()),1200);
    // GUI can commit a changed owned Sketch with unchanged feature parameters.
    auto draft=*std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id);
    for(auto& point:draft.points)point.x*=2;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,*f.doc().find_container(id),workspace::ProfileEditMode::Replace,draft);
    near(f.volume(),2400);f.run("undo");near(f.volume(),1200);
    // An owned draft cannot conceal that the existing Sketch belongs elsewhere.
    auto stolen=*std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id);
    auto other=document::PartDocument::create_feature_container(sketch);stolen.owner_container_id=other.id;
    const auto original=f.doc();const auto revision=f.part().session.revision();
    bool rejected=false;
    try {workspace::commit_profile(f.live,kernel,f.doc().document_id,other,workspace::ProfileEditMode::Create,stolen);}
    catch(const workspace::ProfileOperationError& error){rejected=std::string(error.code)=="profile_owned";}
    require(rejected && f.part().session.revision()==revision && f.doc().history==original.history && f.doc().sketches.front().serialized()==original.sketches.front().serialized(),"Owned draft transferred another feature's Sketch");
}
void feature_to_sketch_type_transition(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-type-transition"}});
    const auto sketch=f.rectangle(-5,-10,10,20);
    document::FeatureParameters parameters;parameters.sides[0].length=5;
    const auto created=f.create_feature(sketch,parameters);
    const auto id=created.at("container").get<std::string>();
    auto stale=f.doc();
    stale.find_container(id)->placement.reference_valid=false;
    f.part().session.commit(std::move(stale),
        f.part().session.calculated_boundaries());
    auto sketch_only=*f.doc().find_container(id);
    sketch_only.feature.type=document::FeatureType::Sketch;
    // An in-dialog preview can carry a stale draft validity flag. A type
    // change must resolve the shared placement from its real references
    // instead of reusing the former material feature's cached frame.
    sketch_only.placement.reference_valid=false;
    const auto owned=*std::ranges::find(
        f.doc().sketches,sketch,&sketcher::Sketch::id);
    workspace::commit_profile(f.live,kernel,f.doc().document_id,
        sketch_only,workspace::ProfileEditMode::Replace,owned);
    require(f.doc().find_container(id)->feature.type==
                document::FeatureType::Sketch &&
                f.doc().find_container(id)->placement.reference_valid &&
                f.part().session.calculated_boundaries().back().calculation_errors.empty(),
            "Changing a material Feature to Sketch retained a false unresolved state");
    near(f.volume(),0);
    f.run("undo");near(f.volume(),1000);
    f.run("redo");
    require(f.doc().find_container(id)->placement.reference_valid,
        "Feature-to-Sketch Redo restored a false unresolved state");
    auto material=*f.doc().find_container(id);
    material.feature.type=document::FeatureType::Modeling;
    material.placement.reference_valid=false;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,
        material,workspace::ProfileEditMode::Replace,owned);
    require(f.doc().find_container(id)->placement.reference_valid,
        "Changing Sketch back to a material Feature retained a false unresolved state");
    near(f.volume(),1000);
}
void thin_and_cut(const kernel::OcctKernel& kernel,fs::path directory){
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-thin"}});
    const auto sketch=f.sketch();f.run("sketch.circle.create",{{"sketch",sketch},{"center",{0,0}},{"radius_mm",5}});
    document::FeatureParameters parameters;parameters.result_type=document::ProfileResultType::Thin;parameters.thin_thickness=1;parameters.sides[0].length=3;
    const auto made=f.create_feature(sketch,parameters);const auto id=made.at("container").get<std::string>();near(f.volume(),27*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["thin_mode"]="other_side";});near(f.volume(),33*std::numbers::pi);
    f.run("undo");near(f.volume(),27*std::numbers::pi);f.run("redo");near(f.volume(),33*std::numbers::pi);
    f.reject_feature(id,[](auto& p){p["thin_mode"]="one_side";p["thin_thickness"]=8;},"profile_rejected");
    f.set_feature(id,[](auto& p){p["result_type"]="solid";});near(f.volume(),75*std::numbers::pi);
    f.run("new",{{"type","part"},{"name","profile-cut"}});f.stock(10,10,10);
    const auto cut_sketch=f.rectangle(2,2,2,2);parameters={};parameters.sides[0].extrusion_extent=document::EndCondition::ThroughAll;
    const auto cut=f.create_feature(cut_sketch,parameters,{{"combine","subtract"}});const auto cut_id=cut.at("container").get<std::string>();near(f.volume(),980);
    // Stock is centred at the Origin; one side cuts only half its depth.
    f.set_feature(cut_id,[](auto& p){p["sides"][1]["operation"]="extrude";p["sides"][1]["extrusion_extent"]="through_all";});near(f.volume(),960);
    f.run("undo");near(f.volume(),980);f.run("redo");near(f.volume(),960);
}
#include "profile_point_end_verification.inc"
#include "profile_native_point_end_verification.inc"
void up_to_corrections(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-target-corrections"}});
    const auto upper=f.run("construction.create",{{"kind","plane"},{"name","Correction end"},{"base_plane","xy"},{"offset_mm",7}});
    const auto sketch=f.rectangle(0,0,10,8);document::FeatureParameters parameters;
    document::ExtrusionParameters::EndTarget target;target.reference={upper.at("entity"),"plane",{}};
    parameters.sides[0].extrusion_extent=document::EndCondition::UpTo;parameters.sides[0].targets={target};
    const auto id=f.create_feature(sketch,parameters).at("container").get<std::string>();
    for(double correction:{1.,-1.,0.}) {
        f.set_feature(id,[&](auto& p){p["sides"][0]["up_to"]={{"length_correction",correction},{"angle_correction_degrees",0},{"retained_patches",Json::array()}};});
        near(f.volume(),(7+correction)*80);
        near(f.doc().find_container(id)->feature.sides[0].up_to.length_correction,correction);
    }
    f.reject_feature(id,[](auto& p){p["sides"][0]["up_to"]={{"unexpected",1}};},"invalid_arguments");
    auto locked=f.doc();locked.find_container(id)->value_locks.insert("side0_up_to_length_correction");
    f.part().session.commit(std::move(locked),f.part().session.calculated_boundaries());
    f.reject_feature(id,[](auto& p){p["sides"][0]["up_to"]={{"length_correction",1},{"angle_correction_degrees",0},{"retained_patches",Json::array()}};},"value_locked");
    f.run("undo");f.run("undo");near(f.volume(),480);f.run("redo");near(f.volume(),560);f.run("save");
    std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"profile-target-corrections.prtz",&cache);
    near(reopened.find_container(id)->feature.sides[0].up_to.length_correction,0);near(exact_volume(kernel,cache.back()),560);
    std::cout<<"CLI Up To corrections: zero/nonzero, both signs, locks, atomic errors, Undo/Redo and native reopen passed\n";
}
void end_targets(const kernel::OcctKernel& kernel,fs::path directory) {
    up_to_corrections(kernel,directory);
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-targets"}});
    const auto upper=f.run("construction.create",{{"kind","plane"},{"name","Upper"},{"base_plane","xy"},{"offset_mm",7}});
    const auto lower=f.run("construction.create",{{"kind","plane"},{"name","Lower"},{"base_plane","xy"},{"offset_mm",-3}});
    const auto sketch=f.sketch();f.run("sketch.circle.create",{{"sketch",sketch},{"center",{0,0}},{"radius_mm",5}});
    document::FeatureParameters parameters;
    document::ExtrusionParameters::EndTarget target;target.reference={upper.at("entity"),"plane",{}};target.label="Horní konec";
    parameters.sides[0].extrusion_extent=document::EndCondition::UpTo;parameters.sides[0].targets={target};
    target.reference.owner_id=lower.at("entity");target.label.clear();parameters.sides[1].operation=document::FeatureSideOperation::Extrusion;
    parameters.sides[1].extrusion_extent=document::EndCondition::UpTo;parameters.sides[1].targets={target};
    const auto made=f.create_feature(sketch,parameters);const auto id=made.at("container").get<std::string>();near(f.volume(),250*std::numbers::pi);
    require(made.at("parameters").at("sides")[0].at("targets")[0].at("owner")==upper.at("entity"),"Original target identity was not resolved");
    f.set_feature(id,[](auto& p){p["symmetric"]=true;});near(f.volume(),350*std::numbers::pi);
    f.run("undo");near(f.volume(),250*std::numbers::pi);f.run("redo");near(f.volume(),350*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["symmetric"]=false;});near(f.volume(),250*std::numbers::pi);
    f.run("construction.set",{{"construction",upper.at("construction")},{"offset_mm",9}});near(f.volume(),250*std::numbers::pi);
    f.run("regenerate");near(f.volume(),300*std::numbers::pi);
    near(f.doc().find_container(id)->feature.sides[0].targets.front().fallback_origin.z,9);
    // Duplicate limits fail the existing definition validation before lookup.
    f.reject_feature(id,[](auto& p){auto t=p["sides"][0]["targets"][0];p["sides"][0]["targets"].push_back(t);},"invalid_arguments",{{"name","partial"}});
    f.reject_feature(id,[](auto& p){p["sides"][0]["targets"][0]["key"]="missing";},"missing_reference");
    f.reject_feature(id,[](auto& p){p["sides"][0]["targets"][0]["instance_path"]="/unrelated";},"invalid_reference");
    f.reject_feature(id,[](auto& p){p["sides"][0]["targets"][0]["surprise"]=true;},"invalid_arguments");
    f.reject_feature(id,[&](auto& p){p["sides"][0]["targets"]=p["sides"][1]["targets"];},"profile_rejected");
    const auto later=f.run("construction.create",{{"kind","plane"},{"name","Later"},{"base_plane","xy"},{"offset_mm",12}});
    f.reject_feature(id,[&](auto& p){p["sides"][0]["targets"][0]["owner"]=later.at("entity");},"invalid_reference_source");
    f.reject("history.move",{{"object",id},{"before",upper.at("construction")}},"history_dependency");
    const auto removed=f.host.execute({{"command","history.delete"},{"arguments",{{"object",upper.at("construction")}}}});
    require(!removed.ok&&removed.code=="calculation_errors"&&f.doc().find_construction(upper.at("construction"))==nullptr,"Deleting an earlier reference did not preserve the edit with downstream diagnostics");
    require(f.part().session.calculated_boundaries().back().calculation_errors.contains(id),"Dependent profile has no missing-target diagnostic");
    f.run("undo");near(f.volume(),300*std::numbers::pi);
    f.run("save");std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"profile-targets.prtz",&cache);
    require(reopened.find_container(id)->feature==f.doc().find_container(id)->feature,"End target native data changed on reopen");near(exact_volume(kernel,cache.back()),300*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["sides"][0]["extrusion_extent"]="length";p["sides"][0]["length"]=5;p["sides"][0]["targets"]=Json::array();p["sides"][1]["operation"]="none";p["sides"][1]["targets"]=Json::array();});near(f.volume(),125*std::numbers::pi);
    f.run("undo");near(f.volume(),300*std::numbers::pi);
    f.set_feature(id,[&](auto& p){p["sides"][0]["operation"]="none";p["sides"][1]["targets"][0]["owner"]=f.doc().document_id+":origin";p["sides"][1]["targets"][0]["key"]="origin:plane:xy";},{{"placement",{{"z",4}}}});
    near(f.volume(),100*std::numbers::pi);
}
void original_body_target_commands(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-body-target"}});
    const auto stock=f.stock(20,20,20).at("container").get<std::string>();
    const auto source_body=f.doc().body_history.active_body_id();
    f.run("placement.set",{{"object",source_body},{"values",{{"reference_offset:0",10}}}});
    const auto packet=f.part().session.calculated_boundaries().back().mesh.original_references;
    std::optional<kernel::FaceReference> face;
    for(std::size_t i=0;i<packet.triangle_references.size();++i) {
        const auto& ref=packet.triangle_references[i];if(ref.owner_id!=stock)continue;
        bool top=true;for(std::size_t j=0;j<3;++j)top=top && std::abs(packet.vertices[packet.triangles[i*3+j]].z-20)<1e-7;
        if(top){face=ref;break;}
    }
    require(face.has_value(),"Missing placed stock top reference");
    const auto profile_body=f.run("body.create",{{"name","Dependent"}}).at("body").get<std::string>();
    f.run("placement.set",{{"object",profile_body},{"values",{{"reference_offset:0",5}}}});
    const auto sketch=f.sketch();f.run("sketch.circle.create",{{"sketch",sketch},{"center",{0,0}},{"radius_mm",5}});
    document::FeatureParameters parameters;parameters.sides[0].extrusion_extent=document::EndCondition::UpTo;
    document::ExtrusionParameters::EndTarget target;target.reference={face->owner_id,face->semantic_key,{}};parameters.sides[0].targets={target};
    const auto profile=f.create_feature(sketch,parameters).at("container").get<std::string>();
    near(f.volume(),8000+375*std::numbers::pi);
    near(f.doc().find_container(profile)->feature.sides[0].targets.front().fallback_origin.z,15);
    f.run("body.activate",{{"body",source_body}});f.set_feature(stock,[](auto& p){p["sides"][0]["length"]=11;});
    near(f.volume(),8800+400*std::numbers::pi);
    near(f.doc().find_container(profile)->feature.sides[0].targets.front().fallback_origin.z,16);
    f.run("undo");near(f.volume(),8000+375*std::numbers::pi);f.run("redo");near(f.volume(),8800+400*std::numbers::pi);
    f.run("save");std::vector<kernel::BodyResult> cache;
    auto reopened=document::PartDocument::load(directory/"profile-body-target.prtz",&cache);
    near(exact_volume(kernel,cache.back()),8800+400*std::numbers::pi);
    kernel::OcctKernel cold;
    reopened.find_container(profile)->feature.symmetric=true;
    near(exact_volume(cold,cold.evaluate_history_incremental(reopened.kernel_operations(),cache).back()),8800+800*std::numbers::pi);
}
void revolution(const kernel::OcctKernel& kernel,fs::path directory){
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","profile-revolution"}});
    const auto sketch=f.rectangle(2,0,2,10);document::FeatureParameters parameters;parameters.sides[0].operation=document::FeatureSideOperation::Revolution;parameters.sides[0].angle_degrees=360;
    auto invalid=zima::test::public_feature_parameters(parameters);invalid.erase("sketch_id");f.reject("feature.create",{{"sketch",sketch},{"parameters",invalid}},"profile_rejected");
    const auto axis=f.line(sketch,0,0,0,10);f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});
    const auto second_axis=f.line(sketch,-8,0,-8,10);f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",second_axis},{"centerline",true}});
    require(!std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id)->geometry_visible_in_3d(axis)&&
            !std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id)->geometry_visible_in_3d(second_axis),
        "New construction axes are unexpectedly visible before rotation commit");
    const auto made=f.create_feature(sketch,parameters);const auto id=made.at("container").get<std::string>();near(f.volume(),120*std::numbers::pi);
    require(made.at("parameters").at("axis_segment_id")==axis,"Revolution did not use exact native centerline identity");
    const auto& committed_sketch=*std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id);
    require(committed_sketch.geometry_visible_in_3d(axis)&&
            !committed_sketch.geometry_visible_in_3d(second_axis),
        "Revolution did not expose only its first selected Sketch axis in 3D");
    auto hidden_axis=f.doc();auto& hidden_sketch=*std::ranges::find(hidden_axis.sketches,sketch,&sketcher::Sketch::id);hidden_sketch.set_geometry_visible_in_3d(axis,false);
    require(workspace::revolution_axis_segment_id(hidden_sketch)==axis,"Hiding first construction axis selected another axis");hidden_axis.find_container(id)->feature.axis_segment_id.clear();
    near(kernel.evaluate_history(hidden_axis.kernel_operations()).back().volume,120*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["result_type"]="thin";p["thin_thickness"]=.25;p["thin_mode"]="symmetric";});near(f.volume(),36*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["result_type"]="solid";});near(f.volume(),120*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["sides"][0]["angle_degrees"]=90;});near(f.volume(),30*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["sides"][0]["angle_degrees"]=60;p["sides"][1]["operation"]="revolution";p["sides"][1]["angle_degrees"]=30;});near(f.volume(),30*std::numbers::pi);
    f.set_feature(id,[](auto& p){p["symmetric"]=true;p["sides"][0]["angle_degrees"]=45;});near(f.volume(),30*std::numbers::pi);
    f.reject_feature(id,[](auto& p){p["sides"][0]["angle_degrees"]=361;},"invalid_arguments");
    const auto axis_revision=f.part().session.revision();
    require(!f.set_feature(id,[](auto& p){p["axis_segment_id"]="missing";}).at("changed").get<bool>(),"Resolving the same native construction axis committed a change");
    require(f.part().session.revision()==axis_revision&&f.doc().find_container(id)->feature.axis_segment_id==axis,"Construction axis fallback changed identity");
    auto locked=f.doc();locked.find_container(id)->value_locks.insert("side0_angle");f.part().session.commit(std::move(locked),f.part().session.calculated_boundaries());
    f.reject_feature(id,[](auto& p){p["sides"][0]["angle_degrees"]=30;},"value_locked");
    f.run("save");std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"profile-revolution.prtz",&cache);
    require(reopened.find_container(id)->feature==f.doc().find_container(id)->feature,"Revolution native persistence lost axis or parameters");near(exact_volume(kernel,cache.back()),30*std::numbers::pi);
}
void symmetric_endpoint_references(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","symmetric-endpoints"}});
    const auto id=f.stock(10,10,10).at("container").get<std::string>();
    using Identity=std::tuple<std::string,std::string,std::string>;
    const auto identity=[](const auto& r){return Identity{r.owner_id,r.semantic_key,r.instance_path};};
    const auto verify=[&](const kernel::BodyResult& published,double half_length,double offset=0.) {
        const auto& body=published.body_boundaries.empty()?published:
            published.body_boundaries.at(f.doc().body_history.active_body_id()).get().back();
        std::set<Identity> edges,ends,central;
        for(const auto& edge:body.mesh.edges) {
            if(!edge.reference.valid())continue;
            require(edge.edge_treatment_endpoint_references.size()==2,"Symmetric edge has no stable endpoints");
            require(edge.points.size()>=2,"Symmetric edge has no geometry");
            edges.insert(identity(edge.reference));
            for(std::size_t i=0;i<2;++i) {
                const auto& r=edge.edge_treatment_endpoint_references[i];
                const auto& p=i==0?edge.points.front():edge.points.back();
                require(r.valid(),"Symmetric endpoint is invalid");
                near(std::abs(p.x),5);near(std::abs(p.y),5);
                require(std::abs(p.z-offset)<1e-6||std::abs(std::abs(p.z-offset)-half_length)<1e-6,"Endpoint left its analytical box");
                ends.insert(identity(r));if(std::abs(p.z-offset)<1e-6)central.insert(identity(r));
            }
        }
        require(edges.size()==16&&ends.size()==12&&central.size()==4,"Shared profile junctions did not resolve uniquely");
        for(const auto& r:central)
            if(!std::get<1>(r).starts_with("boolean:add:vertex"))
                throw std::runtime_error(
                    "Shared junction bypassed existing Boolean ancestry: "+
                    std::get<1>(r));
        require(body.kernel_vertices.size()==16,"Endpoint inspection replaced original native side bindings");
        for(const auto& binding:body.kernel_vertices)
            require(!binding.reference.semantic_key.starts_with("boolean:add:vertex"),
                "Operational endpoint inspection leaked into source topology ancestry");
        return std::pair{edges,ends};
    };
    const auto baseline=verify(f.part().session.calculated_boundaries().back(),5);
    const auto revision=f.part().session.revision();
    const auto listed=f.run("edge_treatment.edges");require(listed.at("total")==16,"Missing symmetric edges");
    require(f.part().session.revision()==revision,"Endpoint inspection changed the document");
    for(double length:{7.,3.,5.}) {
        f.set_feature(id,[&](auto& p){p["sides"][0]["length"]=length;});
        require(verify(f.part().session.calculated_boundaries().back(),length)==baseline,"Length edit replaced endpoint ancestry");
        near(f.volume(),200*length);
    }
    f.set_feature(id,[](auto& p){p["reversed_sides"]=true;});
    require(verify(f.part().session.calculated_boundaries().back(),5)==baseline,"Reversal changed stable endpoint identities");
    f.set_feature(id,[](auto& p){p["profile_plane_offset"]=11.;});
    verify(f.part().session.calculated_boundaries().back(),5,11.);
    f.run("undo");verify(f.part().session.calculated_boundaries().back(),5);
    f.run("redo");verify(f.part().session.calculated_boundaries().back(),5,11.);
    f.run("undo");f.run("undo");
    f.run("save");std::vector<kernel::BodyResult> saved;
    const auto loaded=document::PartDocument::load(directory/"symmetric-endpoints.prtz",&saved);
    require(verify(saved.back(),5)==baseline,"Native reopen lost endpoint identities");
    kernel::OcctKernel cold;const auto rebuilt=cold.evaluate_history(loaded.kernel_operations());
    require(verify(rebuilt.back(),5)==baseline,"Cold regeneration changed endpoint identities");
    // Both original half-edges must traverse the same complete physical rail.
    std::size_t rails{};Json selected;
    for(const auto& edge:listed.at("items"))if(edge.at("key").get<std::string>().starts_with("generated:")) {
        const auto route=f.run("edge_treatment.route",{{"seed",{{"owner",edge.at("owner")},{"key",edge.at("key")}}}});
        require(route.at("endpoints_complete")==true&&route.at("closed")==false&&route.at("edges").size()==2&&route.at("endpoints").size()==2,
            "Symmetric rail did not cross its shared profile junction");
        near(std::abs(route.at("endpoints")[0].at("position_mm")[2].get<double>()),5);
        near(std::abs(route.at("endpoints")[1].at("position_mm")[2].get<double>()),5);
        selected=route;++rails;
    }
    require(rails==8,"Missing a logical side of the four symmetric rails");
    auto start=selected.at("endpoints")[0];start.erase("position_mm");
    const auto routes=Json::array({Json{{"edges",selected.at("edges")},{"start",start}}});
    const auto fillet=f.run("fillet.create",{{"routes",routes},{"radius_mm",1}}).at("container");
    const auto measured=[&] {auto b=f.part().session.calculated_boundaries().back();kernel.ensure_body_properties(b);return b.volume;};
    const auto radius_at=[&](const Json& endpoint) {
        const auto position=endpoint.at("position_mm").get<std::array<double,3>>();double maximum=-1;
        for(const auto& edge:f.part().session.calculated_boundaries().back().mesh.edges)
            if(edge.reference.owner_id==fillet.get<std::string>()&&!edge.points.empty()&&std::ranges::all_of(edge.points,[&](const auto& p){return std::abs(p.z-position[2])<1e-6;}))
                for(const auto& p:edge.points)maximum=std::max(maximum,std::hypot(p.x-position[0],p.y-position[1]));
        require(maximum>=0,"Variable Fillet has no real cap curve");return maximum;
    };
    near(measured(),1000-10*(1-std::numbers::pi/4));
    f.run("fillet.set",{{"container",fillet},{"mode","linear"},{"radius_end_mm",2}});
    const auto linear=measured();require(linear>1000-40*(1-std::numbers::pi/4)&&linear<1000-10*(1-std::numbers::pi/4),"Variable symmetric Fillet left constant-radius bounds");
    near(radius_at(selected.at("endpoints")[0]),1);near(radius_at(selected.at("endpoints")[1]),2);
    f.run("fillet.set",{{"container",fillet},{"reverse",true}});near(measured(),linear);
    near(radius_at(selected.at("endpoints")[0]),2);near(radius_at(selected.at("endpoints")[1]),1);
    f.run("undo");near(measured(),linear);f.run("redo");near(measured(),linear);
    f.run("save");saved.clear();const auto rounded=document::PartDocument::load(directory/"symmetric-endpoints.prtz",&saved);
    near(exact_volume(kernel,saved.back()),linear);near(exact_volume(cold,cold.evaluate_history(rounded.kernel_operations()).back()),linear);
    for(int kind=0;kind<4;++kind) {
        f.run("new",{{"type","part"},{"name","joined-endpoints-"+std::to_string(kind)}});
        const auto profile=f.rectangle(2,0,2,10);
        document::FeatureParameters p;p.sides[0].length=5;p.sides[1].length=7;
        p.sides[1].operation=document::FeatureSideOperation::Extrusion;
        if(kind>0) {
            const auto axis=f.line(profile,0,-1,0,11);
            f.run("sketch.segment.centerline",{{"sketch",profile},{"segment",axis},{"centerline",true}});
            p.axis_segment_id=axis;p.sides[1].operation=document::FeatureSideOperation::Revolution;
            p.sides[1].angle_degrees=30;
            if(kind<3) {p.sides[0].operation=document::FeatureSideOperation::Revolution;p.sides[0].angle_degrees=60;}
            if(kind==2) {p.symmetric=true;p.sides[0].angle_degrees=45;}
            if(kind==3)p.sides[1].angle_degrees=90;
        }
        const auto owner=f.create_feature(profile,p).at("container").get<std::string>();
        const double expected=kind==0?240:kind==3?100+30*std::numbers::pi:30*std::numbers::pi;
        near(f.volume(),expected);
        const auto endpoints=[&] {
            const auto rows=f.run("edge_treatment.edges").at("items");
            require(!rows.empty(),"Joined operation has no body edges");
            for(const auto& row:rows)for(const auto& segment:row.at("segments"))
                require(segment.at("endpoints").size()==2,"Joined Extrusion/Revolution lost a native endpoint");
            return rows;
        };
        const auto original=endpoints();
        f.set_feature(owner,[](auto& values){values["reversed_sides"]=true;});near(f.volume(),expected);endpoints();
        f.run("undo");require(endpoints()==original,"Direction Undo replaced endpoint metadata");
        f.run("redo");endpoints();f.run("undo");f.run("save");
        std::vector<kernel::BodyResult> cache;const auto native=document::PartDocument::load(directory/("joined-endpoints-"+std::to_string(kind)+".prtz"),&cache);
        near(exact_volume(kernel,cache.back()),expected);near(exact_volume(cold,cold.evaluate_history(native.kernel_operations()).back()),expected);
    }
}
void retained_definitions(const kernel::OcctKernel& kernel,fs::path directory) {
    Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","retained-feature-definitions"}});
    const auto empty_cut_sketch=f.rectangle(100,100,10,10);
    const auto empty_cut=f.create_feature(empty_cut_sketch,document::FeatureParameters{},{{"combine","subtract"}}).at("container").get<std::string>();
    near(f.volume(),0);
    require(f.part().session.calculated_boundaries().back().calculation_errors.empty(),"Valid first cut acquired a calculation error");
    require(f.doc().find_container(empty_cut)->combine_mode==document::CombineMode::Subtract,"First cut changed operation");
    require(!f.part().session.calculated_boundaries().back().mesh.original_references.triangle_references.empty(),"Empty cut lost its validated tool reference geometry");
    f.run("save");std::vector<kernel::BodyResult> empty_cache;
    auto empty_native=document::PartDocument::load(directory/"retained-feature-definitions.prtz",&empty_cache);
    kernel::OcctKernel cold;const auto empty_rebuilt=workspace::calculate_part_with_resolved_references(cold,empty_native,&empty_cache);
    require(empty_rebuilt.back().calculation_errors.empty()&&empty_rebuilt.back().mesh.triangles.empty(),"Native empty cut introduced material or failed on reopening");
    f.stock(10,10,10);near(f.volume(),1000);
    const auto miss_sketch=f.rectangle(150,150,10,10);
    const auto miss=f.create_feature(miss_sketch,document::FeatureParameters{},{{"combine","subtract"}}).at("container").get<std::string>();
    near(f.volume(),1000);require(f.part().session.calculated_boundaries().back().calculation_errors.empty(),"Disjoint cut was rejected");
    f.run("undo");near(f.volume(),1000);f.run("redo");require(f.doc().find_container(miss),"No-op cut Redo lost definition");
    const auto input=f.part().session.calculated_boundaries().back();
    const auto edge=std::ranges::find_if(input.mesh.edges,[](const auto& edge) {return !edge.parameter_seam&&edge.edge_treatment_side_references.size()==2;});
    require(edge!=input.mesh.edges.end(),"Failure fixture has no real input edge");
    auto fillet=document::PartDocument::create_fillet_container({edge->reference});
    fillet.edge_treatment.routes={{edge->reference}};fillet.edge_treatment.primary_size=100;
    const auto failed_id=fillet.id;
    const auto previous_revision=f.part().session.revision();
    require(workspace::commit_edge_treatment(f.live,kernel,f.doc().document_id,fillet,workspace::EdgeTreatmentEditMode::Create),"Failed feature definition was refused");
    require(f.doc().find_container(failed_id)&&f.part().session.revision()==previous_revision+1,"Failure lost its history transaction");
    require(f.part().session.calculated_boundaries().back().calculation_errors.contains(failed_id),"Failure was not attached to its feature");
    near(f.volume(),1000);
    require(f.part().session.calculated_boundaries().back().kernel_shape==input.kernel_shape,"Failure did not retain the exact real input");
    const auto failed_fingerprint=f.part().session.calculated_boundaries().back().source_fingerprint;
    fillet.edge_treatment.primary_size=200;
    require(workspace::commit_edge_treatment(f.live,kernel,f.doc().document_id,fillet,workspace::EdgeTreatmentEditMode::Replace),"Already failed definition could not retain a successive correction");
    require(f.doc().find_container(failed_id)->edge_treatment.primary_size==200&&f.part().session.calculated_boundaries().back().source_fingerprint!=failed_fingerprint,"Failed correction reused stale geometry input");
    f.run("save");std::vector<kernel::BodyResult> failed_cache;
    auto failed_native=document::PartDocument::load(directory/"retained-feature-definitions.prtz",&failed_cache);
    require(failed_native.find_container(failed_id)->edge_treatment==fillet.edge_treatment&&failed_cache.back().calculation_errors.contains(failed_id),"Native reopen lost failed parameters or diagnostics");
    auto failed_rebuilt=workspace::calculate_part_with_resolved_references(cold,failed_native,&failed_cache);
    require(failed_rebuilt.back().calculation_errors.contains(failed_id)&&
        std::abs(exact_volume(cold,failed_rebuilt.back())-1000)<1e-8,
        "Cold failed regeneration lost preceding geometry");
    auto downstream=document::PartDocument::create_feature_container("unused");
    auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
    static_cast<void>(sketch.add_rectangle(20,20,25,25));
    downstream.feature.sketch_id=sketch.id;downstream.feature.sides[0].length=5;sketch.owner_container_id=downstream.id;
    workspace::commit_profile(f.live,kernel,f.doc().document_id,downstream,workspace::ProfileEditMode::Create,sketch);
    require(f.doc().find_container(downstream.id)&&
        f.part().session.calculated_boundaries().back().calculation_errors.contains(failed_id)&&
        !f.part().session.calculated_boundaries().back().calculation_errors.contains(downstream.id),
        "A later Feature did not retain the failed definition or use the last valid body");
    near(f.volume(),1125);
    fillet.edge_treatment.primary_size=1;
    require(workspace::commit_edge_treatment(f.live,kernel,f.doc().document_id,fillet,workspace::EdgeTreatmentEditMode::Replace),"Failed definition could not be repaired");
    require(f.part().session.calculated_boundaries().back().calculation_errors.empty()&&f.volume()>1000,"Repair did not restore dependent calculation");
    f.run("undo");near(f.volume(),1125);require(f.part().session.calculated_boundaries().back().calculation_errors.contains(failed_id),"Repair Undo lost the failed state or its valid downstream continuation");
    f.run("redo");require(f.part().session.calculated_boundaries().back().calculation_errors.empty(),"Repair Redo lost valid geometry");
    const auto repaired_revision=f.part().session.revision();fillet.edge_treatment.primary_size=100;
    require(workspace::commit_edge_treatment(f.live,kernel,f.doc().document_id,
            fillet,workspace::EdgeTreatmentEditMode::Replace),
        "A failed edit of working geometry could not retain its definition");
    require(f.part().session.revision()==repaired_revision+1&&
            f.doc().find_container(failed_id)->edge_treatment.primary_size==100&&
            f.part().session.calculated_boundaries().back().calculation_errors.contains(failed_id)&&
            !f.part().session.calculated_boundaries().back().calculation_errors.contains(downstream.id),
        "A failed edit did not become an inspectable unresolved Feature with valid continuation");
    near(f.volume(),1125);
    f.run("undo");
    require(f.part().session.calculated_boundaries().back().calculation_errors.empty(),
        "Failed-edit Undo did not restore the repaired definition");
    f.run("redo");
    require(f.part().session.calculated_boundaries().back().calculation_errors.contains(failed_id),
        "Failed-edit Redo did not restore the unresolved definition");
}
}
int main(int argc,char** argv){try{const auto root=fs::canonical(fs::temp_directory_path());const auto directory=root/("zima-profile-commands-"+document::PartDocument::create_default().document_id);
    require(fs::create_directory(directory),"Cannot create fixture directory");
    if((argc==3||argc==4)&&std::string_view(argv[1])=="--imported-datums") {imported_datums(fs::absolute(fs::u8path(argv[2])),directory,argc==4&&std::string_view(argv[3])=="--large-probe");fs::remove_all(directory);return 0;}
    kernel::OcctKernel kernel;
    if(argc==2&&std::string_view(argv[1])=="--body-point-end-targets") {
        body_vertex_end_targets(kernel,directory);fs::remove_all(directory);return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--point-end-targets") {
        point_end_targets(kernel,directory);fs::remove_all(directory);return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--feature-type-transition") {
        feature_to_sketch_type_transition(kernel,directory);fs::remove_all(directory);
        std::cout<<"Feature-to-Sketch placement resolution, Undo/Redo and reverse transition passed\n";return 0;
    }
    axis_model_presentation(kernel,directory);
    if(argc==2&&std::string_view(argv[1])=="--symmetric-endpoints") {symmetric_endpoint_references(kernel,directory);fs::remove_all(directory);std::cout<<"Symmetric endpoint references passed\n";return 0;}
    if(argc==2&&std::string_view(argv[1])=="--public-naming") {
        retired_profile_commands(kernel,directory);unified_feature(kernel,directory);surfaces(kernel,directory);extrusion(kernel,directory);thin_and_cut(kernel,directory);revolution(kernel,directory);
        fs::remove_all(directory);std::cout<<"Public feature naming, Extrude roundtrip/rejection, surfaces, Thin and cuts passed\n";return 0;
    }
    retired_profile_commands(kernel,directory);front_reference();touching_features(kernel,directory);drafted_feature(kernel,directory);unified_feature(kernel,directory);surfaces(kernel,directory);sheet_cut_methods(kernel,directory);extrusion(kernel,directory);thin_and_cut(kernel,directory);end_targets(kernel,directory);original_body_target_commands(kernel,directory);revolution(kernel,directory);
    point_end_targets(kernel,directory);
    body_vertex_end_targets(kernel,directory);
    directed_rotation_targets(kernel,directory);
    retained_definitions(kernel,directory);
    require(directory.parent_path()==root,"Unexpected cleanup path");fs::remove_all(directory);std::cout<<"Profile commands: native ownership, exact solid volumes, Thin walls, cuts, dimensions, locks, atomic errors and Undo/Redo passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
