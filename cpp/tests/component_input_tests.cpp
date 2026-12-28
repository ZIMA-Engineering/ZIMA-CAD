#include <zima/workspace/component_inputs.hpp>
#include <iostream>
#include "body_measurement_fixture.hpp"
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/kernel/stable_id.hpp>
#include <filesystem>

namespace {
using namespace zima;
using namespace workspace::component_inputs;

void check(bool value) {if(!value)throw std::runtime_error("Component input contract failed");}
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
        elbow(path);
        if(argc==1)std::filesystem::remove_all(path);
        std::cout<<"Component angle drafts and rejection checks passed\n";
        return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
