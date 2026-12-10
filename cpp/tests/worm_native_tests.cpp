#include "body_measurement_fixture.hpp"
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/feature_parameter_dimensions.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax1.hxx>
#include <zima/kernel/dimension_layout.hpp>
#include <TopExp_Explorer.hxx>
#include <iostream>
#include <iomanip>
#include <set>
#include <numbers>
#include <chrono>
#include <fstream>
using namespace zima;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void same_history(const document::PartDocument& before,const document::PartDocument& after) {
    if(before.history!=after.history) {
        for(std::size_t i=0;i<before.history.size()&&i<after.history.size();++i) {
            const auto& a=before.history[i];const auto& b=after.history[i];
            if(a==b)continue;
            std::cerr<<"History difference "<<a.id<<": feature="<<(a.feature!=b.feature)
                <<" extrusion="<<(a.extrusion!=b.extrusion)<<" revolution="<<(a.revolution!=b.revolution)
                <<" placement="<<(a.placement!=b.placement)<<" derived="<<(a.derived_copy!=b.derived_copy)
                <<" origin="<<(a.container_origin!=b.container_origin)<<" gear="<<(a.mech_gear!=b.mech_gear)<<'\n';
        }
        std::ofstream("wheel-history-before.ini")<<before.serialized();
        std::ofstream("wheel-history-after.ini")<<after.serialized();
        throw std::runtime_error("Worm wheel native history changed on reopen");
    }
}
void wheel_definition_case() {
    auto part=document::PartDocument::create_default();part.body_history.create_body("Wheel definition");
    auto parent=workspace::create_mech_gear();parent.mech_gear.kind=document::gear_geometry::Kind::WormWheel;
    parent.mech_gear.teeth=40;parent.mech_gear.cutter_radius=.25;
    parent.placement.x=14;parent.placement.y=-9;parent.placement.z=5;
    parent.placement.rotation_x=parent.placement.absolute_rotation_x=21;
    parent.placement.rotation_y=parent.placement.absolute_rotation_y=-17;
    parent.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
    for(double module:{2.,2.2,1.9,2.1}) {
        parent.mech_gear.module=module;for(auto& side:parent.feature.sides)side.length=2*module;
        part=workspace::prepare_mech_gear(part,parent,{});
        same_history(part,document::PartDocument::from_serialized(part.serialized()));
    }
    std::cout<<"PASS native wheel definition roundtrip without geometry.\n";
}
double volume(const kernel::OcctKernel& engine,const std::vector<kernel::BodyResult>& rows) {
    check(!rows.empty(),"Worm result missing");
    for(const auto& [id,error]:rows.back().calculation_errors)std::cerr<<id<<": "<<error<<'\n';
    check(rows.back().calculation_errors.empty(),"Worm calculation failed");
    const auto shape=kernel::read_calculated_body_shape(rows.back());
    check(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid worm solid");
    unsigned count{};for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++count;
    check(count==1,"Worm must contain one solid");
    return test::measured_volume(engine,rows.back());
}
void native_case(unsigned starts,int hand) {
    const auto begin=std::chrono::steady_clock::now();kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
    const auto body_id=graph.create_body("Worm");part.set_body_history(graph);
    auto parent=workspace::create_mech_gear();auto& g=parent.mech_gear;
    g.kind=document::gear_geometry::Kind::Worm;g.worm_starts=starts;g.worm_hand=hand;g.cutter_radius=.25;
    parent.placement.x=14;parent.placement.y=-9;parent.placement.z=5;
    parent.placement.rotation_x=parent.placement.absolute_rotation_x=21;
    parent.placement.rotation_y=parent.placement.absolute_rotation_y=-17;
    parent.feature.sides[0].length=6;
    parent.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;parent.feature.sides[1].length=6;
    const auto calls=kernel::body_calculation_count.load();
    const auto draft=workspace::resolve_mech_gear_draft(parent,{});
    check(!workspace::mech_gear_preview_edges(draft).empty(),"Worm authored preview missing");
    check(kernel::body_calculation_count.load()==calls,"Worm draft/preview calculated a solid");
    part=workspace::prepare_mech_gear(part,parent,{});
    check(part.history.size()==2&&part.sketches.size()>=1,"Worm history contains fake cut or Pattern");
    auto rows=workspace::calculate_part_with_resolved_references(engine,part);
    const auto before=volume(engine,rows);
    check(before>3.14159*7.5*7.5*12&&before<3.14160*12*12*12,"Worm volume outside independent root/tip bounds");
    const auto& refs=rows.back().mesh.original_references;
    std::set<std::string> faces;for(const auto& ref:refs.triangle_references)if(ref.owner_id==parent.id+":blank")faces.insert(ref.semantic_key);
    check(faces.size()>=6*starts,"Worm lost root/flank/tip/cap ancestry");
    const auto pitch=document::gear_pitch_centerline(*part.find_container(parent.id)).original_references.edges.front();
    check(pitch.exact_spline&&std::abs(*pitch.measured_length-20*std::numbers::pi)<1e-10,"Wrong worm pitch circle");
    document::DocumentSession session(part,rows);
    for(double module:{2.2,1.9,2.1}) {
        auto changed=session.document();auto input=*changed.find_container(parent.id);
        document::assign_gear_parameter(input,"gear_module",module);
        changed=workspace::prepare_mech_gear(changed,input,{});
        auto fresh=workspace::calculate_part_with_resolved_references(engine,changed,&session.calculated_boundaries());
        const auto actual=volume(engine,fresh),expected=before*(module/2)*(module/2);
        if(std::abs(actual-expected)>=expected*2e-6)std::cerr<<"starts="<<starts<<" hand="<<hand<<" module="<<module
            <<" actual="<<std::setprecision(17)<<actual<<" expected="<<expected<<" relative="<<(actual-expected)/expected<<'\n';
        check(std::abs(actual-expected)<expected*2e-6,"Worm edit violates area scaling with fixed width");
        session.commit(changed,fresh);check(session.undo()&&session.redo(),"Worm edit Undo/Redo failed");
        std::vector<kernel::BodyResult> cache;
        auto reopened=document::PartDocument::from_serialized(changed.serialized(fresh),&cache);
        check(reopened.history==changed.history,"Worm native history changed on reopen");
        auto cold=workspace::calculate_part_with_resolved_references(engine,reopened);
        check(std::abs(volume(engine,cold)-actual)<actual*1e-8,"Cold worm differs from saved result");
        std::set<std::string> regenerated;for(const auto& ref:cold.back().mesh.original_references.triangle_references)
            if(ref.owner_id==parent.id+":blank")regenerated.insert(ref.semantic_key);
        check(regenerated==faces,"Worm parameter edit changed authored face identity");
    }
    std::cout<<"PASS native worm starts="<<starts<<" hand="<<hand<<" volume="<<before<<" elapsed="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<" s\n";
}
void wheel_case(unsigned starts,int hand) {
    const auto begin=std::chrono::steady_clock::now();kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
    graph.create_body("Worm wheel");part.set_body_history(graph);
    auto parent=workspace::create_mech_gear();auto& g=parent.mech_gear;
    g.kind=document::gear_geometry::Kind::WormWheel;g.teeth=40;g.worm_starts=starts;g.worm_hand=hand;g.cutter_radius=.25;
    parent.placement.x=14;parent.placement.y=-9;parent.placement.z=5;
    parent.placement.rotation_x=parent.placement.absolute_rotation_x=21;
    parent.placement.rotation_y=parent.placement.absolute_rotation_y=-17;
    parent.feature.sides[0].length=4;
    parent.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;parent.feature.sides[1].length=4;
    const auto calls=kernel::body_calculation_count.load();
    const auto draft=workspace::resolve_mech_gear_draft(parent,{});
    check(!workspace::mech_gear_preview_edges(draft).empty(),"Worm wheel authored preview missing");
    check(kernel::body_calculation_count.load()==calls,"Worm wheel draft calculated a solid");
    part=workspace::prepare_mech_gear(part,parent,{});
    check(part.history.size()==4,"Worm wheel lost its native blank/cut/Pattern");
    check(draft.blank.feature.sides[0].operation==document::FeatureSideOperation::Revolution,"Worm wheel blank is not a native Revolution");
    std::cout<<"Wheel draft prepared; calculating starts="<<starts<<" hand="<<hand<<'\n';
    auto rows=workspace::calculate_part_with_resolved_references(engine,part);
    const auto before=volume(engine,rows);
    check(before>3.14159*37.5*37.5*8&&before<3.14160*44*44*8,"Worm wheel volume outside root/tip bounds");
    const auto identities=[&](const auto& result) {
        std::set<std::string> ids;for(const auto& ref:result.back().mesh.original_references.triangle_references)
            if(ref.owner_id==parent.id+":cut")ids.insert(ref.semantic_key);return ids;
    };
    const auto faces=identities(rows);check(faces.size()>=4,"Worm wheel lost generated flank/root ancestry");
    const auto pitch=document::gear_pitch_centerline(*part.find_container(parent.id)).original_references.edges.front();
    check(pitch.exact_spline&&std::abs(*pitch.measured_length-80*std::numbers::pi)<1e-10,"Wrong worm wheel pitch circle");
    auto worm_part=document::PartDocument::create_default();document::BodyHistoryGraph worm_graph;
    worm_graph.create_body("Mating worm");worm_part.set_body_history(worm_graph);
    auto worm_parent=workspace::create_mech_gear();worm_parent.mech_gear=g;worm_parent.mech_gear.kind=document::gear_geometry::Kind::Worm;
    worm_parent.feature.sides[0].length=6;worm_parent.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;worm_parent.feature.sides[1].length=6;
    worm_part=workspace::prepare_mech_gear(worm_part,worm_parent,{});
    const auto worm_rows=workspace::calculate_part_with_resolved_references(engine,worm_part);
    volume(engine,worm_rows);const auto worm_shape=kernel::read_calculated_body_shape(worm_rows.back());
    const auto& pl=part.find_container(parent.id)->placement;
    const auto frame=kernel::annotation_frame({pl.x,pl.y,pl.z},{pl.rotation_x,pl.rotation_y,pl.rotation_z});
    gp_Trsf world;world.SetValues(frame.axes[0].x,frame.axes[1].x,frame.axes[2].x,pl.x,
        frame.axes[0].y,frame.axes[1].y,frame.axes[2].y,pl.y,frame.axes[0].z,frame.axes[1].z,frame.axes[2].z,pl.z);
    const auto wheel_shape=BRepBuilderAPI_Transform(kernel::read_calculated_body_shape(rows.back()),world.Inverted(),true).Shape();
    gp_Trsf mate;mate.SetValues(1,0,0,50,0,0,-1,0,0,1,0,0);
    for(unsigned phase=0;phase<=9;++phase) {
        const bool negative=phase==9;const double angle=negative?std::numbers::pi/(2*starts):2*std::numbers::pi*phase/8;
        gp_Trsf spin;spin.SetRotation(gp_Ax1({},gp_Dir(0,0,1)),angle);
        const auto first=BRepBuilderAPI_Transform(worm_shape,mate*spin,true).Shape();
        spin.SetRotation(gp_Ax1({},gp_Dir(0,0,1)),negative?0:angle*hand*starts/40);
        const auto second=BRepBuilderAPI_Transform(wheel_shape,spin,true).Shape();
        BRepAlgoAPI_Common common(first,second);check(common.IsDone(),"Native worm pair intersection failed");
        GProp_GProps properties;BRepGProp::VolumeProperties(common.Shape(),properties,1e-9);
        BRepExtrema_DistShapeShape distance(first,second);check(distance.IsDone(),"Native worm pair distance failed");
        std::cout<<"Native pair phase="<<phase<<" overlap="<<properties.Mass()<<" distance="<<distance.Value()<<'\n';
        check(negative?properties.Mass()>.01:std::abs(properties.Mass())<.005&&distance.Value()<.001,
            "Native worm pair lost contact, interferes, or failed its negative control");
    }
    document::DocumentSession session(part,rows);
    for(double module:{2.2,1.9,2.1}) {
        auto changed=session.document();auto input=*changed.find_container(parent.id);
        document::assign_gear_parameter(input,"gear_module",module);
        for(auto& side:input.feature.sides)side.length=2*module;
        changed=workspace::prepare_mech_gear(changed,input,{});
        auto fresh=workspace::calculate_part_with_resolved_references(engine,changed,&session.calculated_boundaries());
        const auto actual=volume(engine,fresh),expected=before*std::pow(module/2,3);
        std::cout<<"Wheel edit module="<<module<<" volume="<<actual<<" scale error="<<(actual-expected)/expected<<'\n';
        check(std::abs(actual-expected)<expected*2e-5,"Worm wheel edit violates uniform volume scaling");
        session.commit(changed,fresh);check(session.undo()&&session.redo(),"Worm wheel Undo/Redo failed");
        std::vector<kernel::BodyResult> cache;
        const auto save_begin=std::chrono::steady_clock::now();
        auto reopened=document::PartDocument::from_serialized(changed.serialized(fresh),&cache);
        const double save_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-save_begin).count();
        same_history(changed,reopened);
        auto cold=workspace::calculate_part_with_resolved_references(engine,reopened);
        check(std::abs(volume(engine,cold)-actual)<actual*1e-8,"Cold worm wheel differs from saved result");
        check(identities(cold)==faces,"Worm wheel edit changed authored face identity");
        std::cout<<"Wheel save/reopen="<<save_seconds<<" s\n";
    }
    std::cout<<"PASS native worm wheel starts="<<starts<<" hand="<<hand<<" volume="<<before<<" elapsed="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<" s\n";
}
}
int main(int argc,char** argv){try{std::cout.setf(std::ios::unitbuf);
    if(argc>1&&std::string(argv[1])=="--wheel-definition"){wheel_definition_case();return 0;}
    if(argc>1&&std::string(argv[1])=="--wheel"){wheel_case(1,1);wheel_case(2,-1);return 0;}
    for(unsigned n:{1u,2u,4u})for(int h:{-1,1})native_case(n,h);return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
