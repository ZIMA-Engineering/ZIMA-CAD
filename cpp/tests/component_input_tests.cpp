#include <zima/workspace/component_inputs.hpp>
#include <zima/workspace/catalogue_copy.hpp>
#include <zima/workspace/component_copy.hpp>
#include <zima/workspace/file_removal_operations.hpp>
#include <zima/workspace/file_rename_operations.hpp>
#include <zima/document/catalogue.hpp>
#include <zima/document/metadata.hpp>
#include <zima/workspace/routing_ports.hpp>
#include <zima/workspace/pipe_route.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <iostream>
#include <source_location>
#include "body_measurement_fixture.hpp"
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/kernel/stable_id.hpp>
#include <filesystem>

namespace {
using namespace zima;
using namespace workspace::component_inputs;

void check(bool value,std::source_location source=std::source_location::current()) {
    if(!value)throw std::runtime_error("Component input contract failed on line "+std::to_string(source.line()));
}
template<class F> void reject(F attempt) {
    try {attempt();} catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("Invalid binding accepted");
}
auto component(const std::string& id,bool sheet) {
    auto part=document::PartDocument::create_default();
    part.document_id=id;
    part.user_parameters["turn"]="90";
    auto& f=part.history.emplace_back();
    f.id=id+"-feature";
    f.feature_kind=sheet?document::FeatureKind::Bend:document::FeatureKind::Feature;
    if(sheet)f.bend.angle_degrees=90;
    else {
        f.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
        f.feature.sides[0].angle_degrees=90;
    }
    const auto key=sheet?"parameter:angle":"parameter:side0_angle";
    part.dimension_identifiers.synchronize({{f.id,key,"Turn",document::DimensionQuantity::Angle}});
    const auto name=part.dimension_identifiers.identifier(f.id,key);
    check(workspace::relation_inputs(part,{}).contains(name));
    part.relations=name+" = turn\nrequire(turn > 0)\n";
    return part;
}
void run() {
    auto top=assembly::AssemblyDocument::create_default();
    auto sub=assembly::AssemblyDocument::create_default();
    top.document_id="layout";
    sub.document_id="corner";
    sub.user_parameters["turn"]="90";
    const auto attach=[](auto& parent,std::string occurrence,std::string id) {
        auto& child=parent.components.emplace_back();
        child.occurrence_id=occurrence;
        child.source_document_id=id;
        if(id=="corner")child.source_kind=assembly::ComponentSourceKind::Assembly;
    };
    attach(top,"corner-1","corner");
    attach(sub,"elbow-1","elbow");
    attach(sub,"elbow-2","elbow");
    attach(sub,"plate-1","plate");
    attach(sub,"variant","elbow:family:45");
    auto elbow=component("elbow",false),plate=component("plate",true),variant=component("elbow:family:45",false);
    plate.document_units["Angle"]="rad";
    std::map<Port,Units> declared;
    for(const auto& id:{"elbow","plate","corner","elbow:family:45"})declared[{id,"turn"}]=angle;
    const auto turn=[](double x,double y) {
        if(std::hypot(x,y)<1.e-10)throw std::invalid_argument("No tangent");
        // Incoming unit X, outgoing vector (x,y,0). Use unsigned sweep.
        return document::RelationInput{{std::atan2(std::abs(y),x)*180/std::numbers::pi,angle}};
    };
    const auto sixty=turn(1,std::sqrt(3.)),fortyFive=turn(1,1);
    const Binding primary{sub,"elbow-1","turn",sixty};
    for(double deg:{60.,45.,120.,60.}) {
        const auto radians=deg*std::numbers::pi/180;
        const auto measured=turn(std::cos(radians),std::sin(radians));
        const auto inherited=DraftInputs(declared,{},{{top,"corner-1","turn",measured}}).prepare(sub);
        const document::RelationInput forwarded{{std::stod(inherited.user_parameters.at("turn")),angle}};
        DraftInputs draft(declared,{{"layout",{"corner"}}},{{inherited,"plate-1","turn",forwarded},
            {inherited,"elbow-1","turn",forwarded},{inherited,"elbow-2","turn",forwarded},
            {inherited,"variant","turn",fortyFive}});
        check(std::abs(draft.prepare(elbow).history.front().feature.sides[0].angle_degrees-deg)<1.e-9);
        check(std::abs(draft.prepare(plate).history.front().bend.angle_degrees-deg)<1.e-9);
        check(std::abs(draft.prepare(variant).history.front().feature.sides[0].angle_degrees-45)<1.e-9);
    }
    reject([&]{DraftInputs(declared,{},{primary,{sub,"elbow-2","turn",fortyFive}});});
    reject([&]{DraftInputs(declared,{{"elbow",{"layout"}},{"layout",{"corner"}}},{primary});});
    reject([&]{DraftInputs(declared,{{"corner",{"corner"}}},{primary});});
    reject([&]{DraftInputs(declared,{},{{top,"elbow-1","turn",sixty}});});
    reject([&]{DraftInputs({},{},{primary});});
    reject([&]{auto b=primary;b.measurement.calculated=true;DraftInputs(declared,{},{b});});
    reject([&]{auto b=primary;b.measurement.value.units=length;DraftInputs(declared,{},{b});});
    reject([&]{auto b=elbow;b.relations+="turn = 45\n";DraftInputs(declared,{},{primary}).prepare(b);});
    reject([&]{DraftInputs(declared,{},{{sub,"elbow-1","turn",turn(1,0)}}).prepare(elbow);});
    reject([&]{turn(0,0);});
    check(elbow.history.front().feature.sides[0].angle_degrees==90&&plate.history.front().bend.angle_degrees==90);
    check(sub.user_parameters.at("turn")=="90");
}

namespace fs=std::filesystem;
void routing_ports(const fs::path& directory) {
    using namespace kernel::sheet_material;
    workspace::Workspace live;
    kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();
    const auto id=part.document_id;
    document::BodyHistoryGraph graph;
    (void)graph.create_body("Flange");part.set_body_history(graph);
    part.name="Flange";
    live.add_part(std::move(part),{},directory/"Flange.prtz");
    auto sketch=sketcher::Sketch::create_default();
    (void)sketch.add_circle(0,0,20);
    (void)sketch.add_circle(0,0,6);
    (void)sketch.add_circle(12,0,2);
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.feature.sides[0].length=8.;
    workspace::commit_profile(live,engine,id,feature,workspace::ProfileEditMode::Create,sketch);
    auto& session=live.open_part(id)->session;
    const auto& references=session.calculated_boundaries().back().mesh.original_references;
    document::PortReference inlet;
    document::RoutingPort port{1,"Výstup \"A\""};
    for(const auto& face:references.triangle_references)if(face.surface) {
        const auto& s=*face.surface;
        const document::PortReference ref{"face",face.owner_id,face.semantic_key,{}};
        if(s.kind==kernel::SurfaceGeometry::Kind::Plane&&std::abs(s.origin.z-8)<1e-8)port.references[0]=ref;
        if(s.kind==kernel::SurfaceGeometry::Kind::Plane&&std::abs(s.origin.z)<1e-8)inlet=ref;
        if(s.kind==kernel::SurfaceGeometry::Kind::Cylinder&&std::abs(s.radius-6)<1e-8)port.references[1]=ref;
        if(s.kind==kernel::SurfaceGeometry::Kind::Cylinder&&std::abs(s.radius-2)<1e-8)port.references[2]=ref;
    }
    const auto text=document::routing_port_statement(port);
    const auto verify=[&](const auto& frame,kernel::Vec3 point,kernel::Vec3 normal,kernel::Vec3 x) {
        check(frame.has_value()&&frame->clocking.has_value());
        const auto error=sub(frame->point,point);
        check(dot(error,error)<1e-16&&dot(frame->outward,normal)>1.-1e-10&&dot(*frame->clocking,x)>1.-1e-10);
    };
    verify(workspace::resolve_routing_port(port,references),{0,0,8},{0,0,1},{1,0,0});
    auto free=port;free.references[2]={};
    check(!workspace::resolve_routing_port(free,references).value().clocking);
    free.references[1]={"axis","axis","test",{}};
    auto axes=references;axes.axes.push_back({{0,0,7},{0,0,-1},10,{"axis","test",{}}});
    const auto axial=workspace::resolve_routing_port(free,axes);
    check(axial&&std::abs(axial->point.z-8)<1e-8);
    axes.axes.back().direction={0,1,0};
    check(!workspace::resolve_routing_port(free,axes));
    auto bad=port;bad.references[2]=bad.references[1];
    check(!workspace::resolve_routing_port(bad,references));
    bad.references[1].owner_id="missing";
    check(!workspace::resolve_routing_port(bad,references));
    reject([&]{(void)document::RelationProgram(text+"\n"+text);});
    reject([&]{(void)document::RelationProgram("port(\"Bad\")");});
    reject([&]{(void)document::RelationProgram("if true\n"+text+"\nendif");});
    check(workspace::set_model_relations(live,id,text));
    check(session.undo()&&session.document().relations.empty()&&session.redo());
    check(!workspace::set_model_relations(live,id,text));
    session.document().save(directory/"Flange.prtz",session.calculated_boundaries());
    const auto saved=document::PartDocument::load(directory/"Flange.prtz");
    check(document::RelationProgram(saved.relations).routing_ports().at(0)==port);
    auto group=assembly::AssemblyDocument::create_default();
    const auto owner=group.document_id;
    live.add_assembly(std::move(group),directory/"Connections.asmz");
    const auto first=live.insert_open_part(owner,id,"Left");
    const auto second=live.insert_open_part(owner,id,"Right");
    auto& parent=live.open_assembly(owner)->session;
    auto exposed=workspace::occurrence_port(port,assembly::InstancePath{}.child(second));
    reject([&]{(void)workspace::set_model_relations(live,id,document::routing_port_statement(exposed));});
    const auto definition=document::routing_port_statement(exposed);
    check(workspace::set_model_relations(live,owner,definition));
    check(parent.undo()&&parent.document().relations.empty()&&parent.redo());
    auto moved=parent.document();
    moved.find_occurrence(second)->placement={55.,20.,5.,90.,0.,0.};
    parent.commit(std::move(moved));
    workspace::regenerate_assembly(live,engine,owner);
    const auto& model=live.open_assembly(owner)->session.document();
    const auto packet=assembly::scene_reference_geometry(model,model.build_scene().original_references);
    verify(workspace::resolve_routing_port(exposed,packet),{55,12,5},{0,-1,0},{1,0,0});
    verify(workspace::resolve_routing_port(workspace::occurrence_port(port,assembly::InstancePath{}.child(first)),packet),
        {0,0,8},{0,0,1},{1,0,0});
    model.save(directory/"Connections.asmz");
    const auto loaded=assembly::AssemblyDocument::load(directory/"Connections.asmz");
    check(document::RelationProgram(loaded.relations).routing_ports().at(0)==exposed);
    const auto reopened=assembly::scene_reference_geometry(loaded,loaded.build_scene().original_references);
    verify(workspace::resolve_routing_port(exposed,reopened),{55,12,5},{0,-1,0},{1,0,0});
    auto entry=port;entry.name="B";entry.references[0]=inlet;
    check(workspace::set_model_relations(live,id,text+"\n"+document::routing_port_statement(entry)+"\nFLOW_ZETA = 2 * 1.5"));
    const auto resistance=workspace::pipe::fitting_losses(live.open_part(id)->session.document());
    check(resistance.size()==2&&resistance.front().zeta==3.&&resistance.back().zeta==0.);
    assembly::FrameDefinition route;
    route.route.emplace().included.push_back(second);
    const auto fixed=workspace::frame::fixed_fittings(live,live.open_assembly(owner)->session.document(),route);
    check(fixed.size()==1&&fixed.at(second).size()==2);
    verify(std::optional{fixed.at(second)[0]},{55,12,5},{0,-1,0},{1,0,0});
    verify(std::optional{fixed.at(second)[1]},{55,20,5},{0,1,0},{1,0,0});
    std::cout<<"Part and assembly port geometry, occurrence paths, regeneration and native round trips passed\n";
}

// A catalogue cylinder exposes one length and drives two independent
// immediate sources. Test this without any assembly-specific catalogue API.
void cylinder_catalogue(const fs::path& directory) {
    fs::create_directories(directory);
    workspace::Workspace author;
    kernel::OcctKernel kernel;
    const auto parameter=[](auto& doc) {
        doc.user_parameters["STROKE"]=doc.user_parameter_values["STROKE"][""]="20";
        doc.user_parameter_order.push_back("STROKE");
    };
    std::vector<std::string> ids;
    for(bool rod:{false,true}) {
        auto part=document::PartDocument::create_default();
        const auto id=part.document_id;
        ids.push_back(id);
        part.name=rod?"Rod":"Barrel";
        const auto path=directory/(part.name+".prtz");
        parameter(part);
        document::BodyHistoryGraph graph;
        (void)graph.create_body(part.name);
        part.set_body_history(graph);
        author.add_part(std::move(part),{},path);
        auto sketch=sketcher::Sketch::create_default();
        (void)sketch.add_circle(0,0,rod?6:20);
        if(!rod)(void)sketch.add_circle(0,0,16);
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.sides[0].length=rod?70:50;
        workspace::commit_profile(author,kernel,id,feature,workspace::ProfileEditMode::Create,sketch);
        const auto& session=author.open_part(id)->session;
        const auto name=session.document().dimension_identifiers.identifier(feature.id,"parameter:side0_length");
        check(!name.empty());
        const auto local="input(STROKE, length)\n"+name+" = STROKE + "+(rod?"50":"30")+"\n";
        check(workspace::set_model_relations(author,id,local));
        session.document().save(path,session.calculated_boundaries());
    }
    auto cylinder=assembly::AssemblyDocument::create_default();
    const auto id=cylinder.document_id;
    parameter(cylinder);
    cylinder.name="Cylinder";
    const auto source=directory/"Cylinder.asmz";
    author.add_assembly(std::move(cylinder),source);
    std::string rules="input(STROKE, length)\nrequire(STROKE >= 20)\nrequire(on_step(STROKE, 1, 20))\n";
    for(const auto& part:ids) {
        const auto occurrence=author.insert_open_part(id,part,part==ids.front()?"Barrel":"Rod");
        rules+="drive(\""+occurrence+"\", STROKE, length, STROKE)\n";
    }
    check(workspace::set_model_relations(author,id,rules));
    workspace::regenerate_assembly(author,kernel,id);
    author.open_assembly(id)->session.document().save(source);
    for(const std::string value:{"19","237.5","237"}) {
        const auto project=directory/value;
        fs::create_directory(project);
        const auto file=project/"Cylinder.asmz";
        bool accepted=true;
        try{workspace::stage_catalogue_copy({},kernel,source,{id,{},{{"STROKE",value}}},file);}
        catch(const std::exception&){if(value=="237")throw;accepted=false;}
        check(accepted==(value=="237"));
        if(!accepted)continue;
        const auto result=assembly::AssemblyDocument::load(file);
        check(result.components.size()==2&&result.document_id!=id&&result.components[0].source_path!=result.components[1].source_path);
        for(int i=0;i<2;++i) {
            const auto& member=result.components.at(i);
            check(!member.source_missing&&member.source_document_id!=ids.at(i));
            std::vector<kernel::BodyResult> boundaries;
            const auto part=document::PartDocument::load(project/member.source_path,&boundaries);
            check(part.document_id==member.source_document_id&&std::stod(part.user_parameters.at("STROKE"))==237);
            const auto expected=std::numbers::pi*(i?36:400-256)*(i?287:267);
            check(!boundaries.empty()&&std::abs(test::measured_volume(kernel,boundaries.back())-expected)<expected*1.e-6);
            const auto original=document::PartDocument::load(directory/(i?"Rod.prtz":"Barrel.prtz"));
            check(original.document_id==ids.at(i)&&original.user_parameters.at("STROKE")=="20");
        }
    }
}

void elbow(const fs::path& directory) {
    fs::create_directories(directory);
    const auto parameter=[](auto& doc,const std::string& name) {
        doc.user_parameters[name]="90";doc.user_parameter_values[name][""]="90";
        doc.user_parameter_order.push_back(name);
    };
    workspace::Workspace live;
    kernel::OcctKernel kernel;
    auto part=document::PartDocument::create_default();
    const auto p=part.document_id;
    part.name="Elbow";parameter(part,"TURN");
    document::BodyHistoryGraph graph;
    (void)graph.create_body("Tube");
    part.set_body_history(graph);
    live.add_part(std::move(part),{},directory/"Elbow.prtz");
    auto sketch=sketcher::Sketch::create_default();
    (void)sketch.add_circle(50,0,10);
    (void)sketch.add_circle(50,0,8);
    const auto axis=sketch.add_segment(0,-20,0,20);
    sketch.set_segment_centerline(axis,true);
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.feature.axis_segment_id=axis;
    auto& side=feature.feature.sides[0];side.operation=document::FeatureSideOperation::Revolution;side.angle_degrees=90;
    workspace::commit_profile(live,kernel,p,feature,workspace::ProfileEditMode::Create,sketch);
    const auto& initial=live.open_part(p)->session.document();
    const auto name=initial.dimension_identifiers.identifier(feature.id,"parameter:side0_angle");
    check(!name.empty());
    const auto set=[&](const std::string& id,const std::string& text) {
        static_cast<void>(workspace::set_model_relations(live,id,text));
    };
    const auto local="input(TURN, angle)\nrequire(TURN > 0 and TURN < 180)\n"+name+" = TURN\n";
    set(p,local);
    auto sub=assembly::AssemblyDocument::create_default();
    const auto s=sub.document_id;sub.name="Fitting";parameter(sub,"BEND");
    live.add_assembly(std::move(sub),directory/"Fitting.asmz");
    const auto leaf=live.insert_open_part(s,p,"Elbow");
    const auto forward="input(BEND, angle)\ndrive(\""+leaf+"\", TURN, angle, BEND)\n";
    set(s,forward);
    auto top=assembly::AssemblyDocument::create_default();
    const auto t=top.document_id;top.name="Route";parameter(top,"ANGLE");
    live.add_assembly(std::move(top),directory/"Route.asmz");
    const auto nested=live.insert_open_assembly(t,s,"Fitting");
    const auto route="drive(\""+nested+"\", BEND, angle, ANGLE)\n";
    set(t,route);
    live.activate(t);live.display_top_level(t);
    const auto verify=[&](const workspace::Workspace& w,double degrees) {
        const auto& session=w.open_part(p)->session;
        const auto& doc=session.document();
        const auto& middle=w.open_assembly(s)->session.document();
        check(std::abs(std::stod(doc.user_parameters.at("TURN"))-degrees)<1e-10);
        check(std::abs(std::stod(middle.user_parameters.at("BEND"))-degrees)<1e-10);
        check(std::abs(doc.find_container(feature.id)->feature.sides[0].angle_degrees-degrees)<1e-10);
        const auto expected=std::numbers::pi*(100-64)*50*degrees*std::numbers::pi/180;
        const auto volume=test::measured_volume(kernel,session.calculated_boundaries().back());
        if(std::abs(volume-expected)>expected*1.e-6)
            throw std::runtime_error(std::format("Elbow volume {} != {}",volume,expected));
        check(std::abs(test::measured_volume(kernel,middle.components.at(0).calculated_source.get())-expected)<expected*1.e-6);
        std::cout<<"Elbow "<<degrees<<" deg, "<<volume<<" mm3\n";
    };
    auto& source=live.open_part(p)->session;
    source.document().save(directory/"Elbow.prtz",source.calculated_boundaries());
    live.open_assembly(s)->session.document().save(directory/"Fitting.asmz");
    live.open_assembly(t)->session.document().save(directory/"Route.asmz");
    verify(live,90);
    {
        const auto stage=directory/"staging";
        fs::create_directory(stage);
        document::CatalogueMetadata meta;
        const auto data=document::read_catalogue_parameters(directory/"Fitting.asmz",meta);
        check(meta.document_id==s&&meta.relations==forward&&data.flat.at("BEND")=="90");
        workspace::stage_catalogue_copy({},kernel,directory/"Fitting.asmz",
            {s,{},{{"BEND","45"}}},stage/"test.asmz");
        const auto published=directory/"Project";
        fs::rename(stage,published);
        const auto copy=assembly::AssemblyDocument::load(published/"test.asmz");
        check(copy.document_id!=s&&std::stod(copy.user_parameters.at("BEND"))==45);
        const auto& component=copy.components.at(0);
        const auto child=fs::canonical(published/component.source_path);
        check(child.string().starts_with(published.string())&&!component.source_missing);
        std::vector<kernel::BodyResult> boundaries;
        const auto detached=document::PartDocument::load(child,&boundaries);
        check(detached.document_id==component.source_document_id&&detached.document_id!=p);
        check(std::stod(detached.user_parameters.at("TURN"))==45);
        const double expected=std::numbers::pi*(100-64)*50*std::numbers::pi/4;
        check(!boundaries.empty()&&std::abs(test::measured_volume(kernel,boundaries.back())-expected)<expected*1.e-6);
        check(std::stod(document::PartDocument::load(directory/"Elbow.prtz").user_parameters.at("TURN"))==90);
        fs::create_directory(stage);
        workspace::stage_catalogue_copy(live,kernel,directory/"Route.asmz",{t,{},{}},stage/"Nested.asmz");
        const auto nestedCopy=assembly::AssemblyDocument::load(stage/"Nested.asmz");
        const auto inner=assembly::AssemblyDocument::load(stage/nestedCopy.components.at(0).source_path);
        check(inner.document_id!=s&&inner.document_id==nestedCopy.components.at(0).source_document_id);
        check(inner.components.at(0).source_document_id!=p&&!inner.components.at(0).source_missing);
        workspace::Workspace library=live;
        library.part_write_error=[directory](const fs::path& path)->std::string{
            return path.parent_path()==directory?"Read only":"";};
        for(const auto& model:{p,s}) {
            const auto part=model==p;
            const auto name=part?"save.prtz":"save.asmz";
            check(library.part_read_only(model));
            try{(void)workspace::prepare_document_file_removal(library,model,true);check(false);}
            catch(const workspace::FileRemovalError& e){check(e.code=="read_only");}
            try{(void)workspace::prepare_document_file_rename(library,model,name,directory,{});check(false);}
            catch(const workspace::FileRenameError& e){check(e.code=="protected_dependency");}
            reject([&]{(void)workspace::prepare_document_save(library,model,directory/name);});
            reject([&]{workspace::copy_catalogue_model(library,model,directory/name);});
            check(!fs::exists(directory/name));
            workspace::copy_catalogue_model(library,model,published/name);
            if(part)check(document::PartDocument::load(published/name).document_id!=p);
            else check(assembly::AssemblyDocument::load(published/name).document_id!=s);
        }
        verify(live,90);
    }
    double previous=90;
    for(int angle:{60,45,120,60}) {
        auto& root=live.open_assembly(t)->session;
        auto draft=root.document();
        draft.user_parameters["ANGLE"]=draft.user_parameter_values["ANGLE"][""]=std::to_string(angle);
        root.commit(std::move(draft));
        verify(live,previous);
        workspace::regenerate_assembly(live,kernel,t);verify(live,angle);
        check(workspace::step_document_history(live,t,workspace::HistoryDirection::Undo));verify(live,previous);
        check(workspace::step_document_history(live,p,workspace::HistoryDirection::Redo));verify(live,angle);
        previous=angle;
    }
    const auto failed=[&] {
        const auto undo=live.open_part(p)->session.revision(),parent=live.open_assembly(s)->session.revision();
        const auto owner=live.open_assembly(t)->session.revision();
        reject([&]{workspace::regenerate_assembly(live,kernel,t);});
        check(live.open_part(p)->session.revision()==undo&&live.open_assembly(s)->session.revision()==parent&&
              live.open_assembly(t)->session.revision()==owner);
        verify(live,60);
    };
    reject([&]{set(t,"bad = model.mass\ndrive(\""+nested+"\", BEND, angle, bad)");});
    reject([&]{set(p,local+"TURN = 30\n");});
    set(t,"bad = 200\ndrive(\""+nested+"\", BEND, angle, bad)");failed();
    set(t,route);set(p,name+" = TURN");failed();set(p,local);
    const auto second=live.insert_open_part(t,p,"Elbow 2");
    set(t,route+"other = 30\ndrive(\""+second+"\", TURN, angle, other)");failed();
    set(t,route+"drive(\""+second+"\", TURN, angle, ANGLE)");
    workspace::regenerate_assembly(live,kernel,t);verify(live,60);
    workspace::Workspace reopened;
    reopened.add_assembly(assembly::AssemblyDocument::load(directory/"Route.asmz"),directory/"Route.asmz");
    auto next=reopened.open_assembly(t)->session.document();
    next.relations="turnAngle = atan2d(1,1)\ndrive(\""+nested+"\", BEND, angle, turnAngle)";
    reopened.open_assembly(t)->session.commit(std::move(next));
    workspace::regenerate_assembly(reopened,kernel,t);verify(reopened,45);
    check(reopened.active_document_id()==t);
    const auto revision=[&] {return std::array{reopened.open_assembly(t)->session.revision(),
        reopened.open_assembly(s)->session.revision(),reopened.open_part(p)->session.revision()};};
    const auto same=revision();
    workspace::regenerate_assembly(reopened,kernel,t);verify(reopened,45);
    check(revision()==same);
    const auto changed=directory/"updated";
    fs::create_directories(changed);
    const auto& updated=reopened.open_part(p)->session;
    updated.document().save(changed/"Elbow.prtz",updated.calculated_boundaries());
    reopened.open_assembly(s)->session.document().save(changed/"Fitting.asmz");
    reopened.open_assembly(t)->session.document().save(changed/"Route.asmz");
    workspace::Workspace saved;
    saved.add_assembly(assembly::AssemblyDocument::load(changed/"Route.asmz"),changed/"Route.asmz");
    workspace::regenerate_assembly(saved,kernel,t);verify(saved,45);
    auto peer=assembly::AssemblyDocument::create_default();
    const auto other=peer.document_id;
    live.add_assembly(std::move(peer),directory/"Peer.asmz");
    const auto shared=live.insert_open_part(other,p,"Shared elbow");
    set(other,"other = 30\ndrive(\""+shared+"\", TURN, angle, other)");
    failed();
}
}
int main(int argc,char** argv) {
    try {run();
        const auto path=argc>1?std::filesystem::absolute(argv[1]):std::filesystem::temp_directory_path()/zima::kernel::make_stable_id();
        elbow(path);routing_ports(path);cylinder_catalogue(path/"Cylinder");
        if(argc==1)std::filesystem::remove_all(path);
        std::cout<<"Component angle drafts and rejection checks passed\n";
        return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
