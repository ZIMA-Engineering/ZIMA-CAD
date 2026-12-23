#include "profile_request_fixture.hpp"
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/assembly/assembly_session.hpp>
#include <zima/assembly/assembly_measurement.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <chrono>
using namespace zima;
using namespace assembly;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void near(double a,double b){if(std::abs(a-b)>1e-7*std::max(1.,std::abs(b)))throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
template<class F> void reject(F operation) {
    try{operation();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid weld accepted");
}
WeldFace face(const PartOccurrence& part,unsigned coordinate,double location) {
    for(const auto& ref:part.calculated_source->mesh.triangle_references) {
        if(!ref.surface||ref.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
        const auto n=ref.surface->axis,p=ref.surface->origin;
        if(std::abs(coordinate?n.z:n.y)>.999999&&std::abs((coordinate?p.z:p.y)-location)<1e-7)
            return {part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
    }
    throw std::runtime_error("Missing fixture face");
}
void run() {
    kernel::OcctKernel k;
    auto doc=AssemblyDocument::create_default();
    const auto add=[&](std::string id,double width,double height,ComponentPlacement placement) {
        auto body=k.evaluate_history({{id,test::ProfilePrism{300,width,height},kernel::BooleanOperation::Add}}).back();
        auto part=AssemblyDocument::create_part_occurrence(id,id,{},body);
        part.placement=placement;part.grounded=true;part.density_kg_mm3=7.85e-6;
        doc.components.push_back(std::move(part));
    };
    add("plate",50,10,{0,0,-10});add("rib",10,20,{});
    doc.synchronize_history();
    const double base=(300*50*10+300*10*20)*7.85e-6;
    near(measure_assembly(doc).mass_kg.value(),base);
    {
        auto joint=doc;
        Weld spots;spots.id=kernel::make_stable_id();
        auto& spec=spots.definition;spec.kind=WeldDefinition::Kind::Spot;
        spec.faces={face(joint.components[0],1,10),face(joint.components[1],1,0)};
        spec.size=5;spec.pitch=30;spec.count=4;spec.full=false;
        spec.spot_x=10;spec.spot_y=-1;
        workspace::calculate_weld(joint,spots);
        check(spots.calculated()&&spots.spots->size()==4&&!spots.solid,"Spot contact missing");
        near(spots.mass_kg(),0);
        const auto verify_spots=[&](const Weld& group){
            for(unsigned i=0;i<4;++i) {
                const auto& spot=group.spots->at(i);
                near(spot.radius,2.5);near(spot.centre.x,115+30*i);near(spot.centre.y,4);near(spot.centre.z,0);
            }
        };
        verify_spots(spots);
        joint.welds.push_back(spots);joint.synchronize_history();
        near(measure_assembly(joint).mass_kg.value(),base);
        near(physical_values(joint).at("model.mass"),base);
        check(workspace::weld_preview(spots).size()==4,"Missing spot wire preview");
        auto invalid=spots;invalid.definition.spot_y=4;
        reject([&]{workspace::calculate_weld(joint,invalid);});
        invalid=spots;invalid.definition.pitch=4;
        reject([&]{workspace::calculate_weld(joint,invalid);});
        invalid=spots;invalid.id=kernel::make_stable_id();
        reject([&]{workspace::calculate_weld(joint,invalid);});
        auto encoded=joint.serialized();
        check(AssemblyDocument::from_serialized(encoded).welds.at(0).spots->size()==4,"Spot round trip");
        encoded["format_version"]=67;
        reject([&]{static_cast<void>(AssemblyDocument::from_serialized(encoded));});
        AssemblySession lap(joint);
        auto detached=joint;detached.components[1].placement.z=1;
        lap.commit(detached);
        check(!lap.document().welds.at(0).calculated()&&lap.document().welds.at(0).route&&
            lap.undo()&&lap.document().welds[0].calculated(),"Detached spot remained active");
        workspace::regenerate_welds(detached);
        check(!detached.welds[0].calculated()&&detached.welds[0].route,"Gap was bridged");
        detached.components[1].placement.z=0;
        workspace::regenerate_welds(detached);verify_spots(detached.welds[0]);
        for(auto& c:joint.components) {
            c.placement.rotation_z=90;c.placement.x=1;c.placement.y=2;
        }
        workspace::regenerate_welds(joint);
        check(joint.welds[0].calculated(),"Rotated spot group invalid");
        near(joint.welds[0].spots->front().centre.x,-3);
        near(joint.welds[0].spots->front().centre.y,117);
    }
    Weld w;w.id=kernel::make_stable_id();
    auto& d=w.definition;d.material="S235JR";d.density_kg_m3=7850;
    d.faces={face(doc.components[0],1,10),face(doc.components[1],0,10)};
    d.full=false;d.offset=25;d.count=4;d.length=40;d.pitch=70;
    auto guide=workspace::weld_guide(doc,d);
    near(guide.first.y,1);near(guide.second.z,1);
    near(guide.start.y,10);near(guide.start.z,0);
    const auto start=std::chrono::steady_clock::now();
    workspace::calculate_weld(doc,w);
    std::cout<<"Four fillet segments in ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    near(w.route->span,300);near(w.solid->get().volume,2560);near(w.mass_kg(),.020096);
    check(!workspace::weld_preview(w).empty(),"Missing authored wire");
    for(bool reverse:{true,false}) {
        auto convex=w;convex.definition.reverse=reverse;convex.definition.crown=1.;
        workspace::calculate_weld(doc,convex);
        const double radius=8.5,theta=2*std::asin(4./radius);
        near(convex.solid->get().volume,160*(16+radius*radius*(theta-std::sin(theta))/2));
    }
    {
        auto row=w;
        auto& run=row.definition;
        run.centred=true;run.count=2;run.length=10;run.pitch=10;
        reject([&]{workspace::calculate_weld(doc,row);});
        run.pitch=9;reject([&]{workspace::calculate_weld(doc,row);});
        run.pitch=20;workspace::calculate_weld(doc,row);
        near(run.offset,135);near(row.solid->get().volume,320);
        auto copy=doc;copy.welds.push_back(row);copy.synchronize_history();
        AssemblySession history(copy);
        copy.components.at(1).placement.x+=10;
        workspace::regenerate_welds(copy);
        const auto inspect=[](const Weld& value,double offset) {
            check(value.calculated()&&value.definition.centred,"Lost centred weld");
            near(value.definition.offset,offset);
            const auto strips=workspace::weld_contacts(value);
            check(strips.size()==2,"Wrong number of segments");
            near(std::abs(strips[1][0].start.x-strips[0][0].start.x),20);
            near(std::abs(strips[0][0].along.x),10);
            near(std::abs(strips[0][0].start.x-value.route->start.x),offset);
        };
        inspect(copy.welds.front(),130);
        inspect(AssemblyDocument::from_serialized(copy.serialized()).welds.front(),130);
        history.commit(copy);check(history.undo(),"Centred weld Undo");inspect(history.document().welds.front(),135);
        check(history.redo(),"Centred weld Redo");inspect(history.document().welds.front(),130);
    }
    auto over=w;over.definition.offset=51;reject([&]{workspace::calculate_weld(doc,over);});
    over=w;over.definition.size=100;reject([&]{workspace::calculate_weld(doc,over);});
    over=w;over.definition.density_kg_m3=0;reject([&]{workspace::calculate_weld(doc,over);});
    const auto before=doc.build_scene().triangles.size();
    AssemblySession session(doc);
    doc.welds.push_back(w);doc.synchronize_history();
    session.commit(doc);check(session.undo()&&session.document().welds.empty(),"Undo lost input");
    check(session.redo()&&session.document().welds.size()==1,"Redo lost deposit");
    auto displaced=doc;displaced.components.at(1).placement.z=5.;
    session.commit(displaced);
    check(!session.document().welds.at(0).solid&&session.document().welds.at(0).route&&
        !measure_assembly(session.document()).mass_kg,"Moving a support retained detached metal");
    check(session.undo()&&session.document().welds.at(0).solid,"Undo did not restore attached metal");
    auto muted=doc;muted.components.at(1).suppressed=true;
    session.commit(muted);
    check(!session.document().welds.at(0).solid&&session.undo(),"Suppressed support retained its weld");
    auto clash=w;clash.id=kernel::make_stable_id();reject([&]{workspace::calculate_weld(doc,clash);});
    const auto verify=[&](const AssemblyDocument& current) {
        const auto measured=measure_assembly(current);
        check(measured.complete&&measured.count==2&&measured.inertia_kg_mm2&&measured.mass_center,"Missing mass properties");
        near(measured.mass_kg.value(),base+.020096);
        near(physical_values(current).at("model.mass"),base+.020096);
        near(measured.volume,212560.);
        near(measured.mass_center->x,150);
        near(measured.mass_center->y,(150000*25.+60000*5.+2560*(10.+4.*std::sqrt(2.)/3.))/212560.);
        near(measured.mass_center->z,(-150000*5.+60000*10.+2560*4.*std::sqrt(2.)/3.)/212560.);
        check(current.build_scene().triangles.size()>before,"Deposit missing from scene");
    };
    verify(doc);
    auto restored=AssemblyDocument::from_serialized(doc.serialized());
    restored.hydrate_sources({},[&](auto& part){
        const auto* src=doc.find_occurrence(part.occurrence_id);
        if(!src)return false;
        part.calculated_source=src->calculated_source;part.density_kg_mm3=src->density_kg_mm3;
        return true;
    });
    check(restored.welds.at(0).definition==d,"Weld input round trip");verify(restored);
    workspace::regenerate_welds(restored);verify(restored);
    auto parent=AssemblyDocument::create_default();
    for(double x:{0.,500.}){
        auto child=AssemblyDocument::create_assembly_occurrence("Child",doc.document_id,{},restored);
        child.placement.x=x;capture_nested_mass(child,restored);parent.components.push_back(child);
    }
    parent.synchronize_history();
    near(measure_assembly(parent).mass_kg.value(),2*(base+.020096));
    near(physical_values(parent).at("model.mass"),2*(base+.020096));
    near(measure_assembly(parent).mass_center->x,measure_assembly(restored).mass_center->x+250);
    auto& first=restored.welds.front();
    first.definition.density_kg_m3=2700;near(measure_assembly(restored).mass_kg.value(),base+.006912);
    first.suppressed=true;near(measure_assembly(restored).mass_kg.value(),base);
    first.suppressed=false;first.definition.faces[0].key="missing";
    workspace::regenerate_welds(restored);
    check(!first.solid&&first.route&&!measure_assembly(restored).mass_kg&&
        !physical_values(restored).contains("model.mass"),"Stale mass after losing a face");
    first.definition=d;workspace::regenerate_welds(restored);verify(restored);
    doc.welds.clear();doc.components[1].placement={0,52,-10};doc.synchronize_history();
    d.kind=WeldDefinition::Kind::Butt;d.full=true;d.size=8;
    d.faces={face(doc.components[0],0,50),face(doc.components[1],0,0)};
    for(bool flip:{false,true}) {
        d.opposite=flip;workspace::calculate_weld(doc,w);near(w.solid->get().volume,4800);
        d.crown=.4;workspace::calculate_weld(doc,w);check(w.solid->get().volume>4800,"Butt reinforcement missing");
        d.crown=0;
    }
    auto rotated=doc;
    for(auto& component:rotated.components) {
        component.placement.rotation_z=180;
        component.placement.y=-component.placement.y;
    }
    auto turned=w;workspace::calculate_weld(rotated,turned);
    near(turned.route->tangent.x,-w.route->tangent.x);
    near(turned.route->start.x,-w.route->start.x);
    near(turned.route->start.z,w.route->start.z);
    near(turned.solid->get().volume,4800);
    d.size=12;reject([&]{workspace::calculate_weld(doc,w);});
    auto empty=AssemblyDocument::create_default().serialized();
    auto old=empty;old["format_version"]=65;old.erase("welds");
    check(AssemblyDocument::from_serialized(old).serialized()==empty,"51/65 conversion");
    old["welds"]=empty["welds"];reject([&]{static_cast<void>(AssemblyDocument::from_serialized(old));});
}
}
int main()try{run();std::cout<<"Assembly welds passed\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
