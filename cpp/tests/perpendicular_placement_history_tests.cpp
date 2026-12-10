#include "profile_solid_fixture.hpp"
#include "body_measurement_fixture.hpp"
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/hole_profiles.hpp>
#include <iostream>
#include <numbers>
#include <filesystem>
using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b){if(!std::isfinite(a)||std::abs(a-b)>1e-8)throw std::runtime_error("History distance: expected "+std::to_string(b)+", got "+std::to_string(a));}
document::HistoryContainer make_target(document::PartDocument& part,unsigned kind,const std::string& source) {
    if(kind==1)return test::rectangular_feature(part,{2,2,2});
    if(kind==3) {
        auto target=document::PartDocument::create_hole_container();
        target.hole.diameter=1.5;target.hole.bore_length=3;
        target.placement.rotation_x=target.placement.absolute_rotation_x=-90;
        target.hole.drill_point_enabled=false;target.hole.entrance_chamfer=0;
        document::update_hole_profiles(target.hole);
        return target;
    }
    if(kind==5) {
        auto target=document::PartDocument::create_thread_container();
        target.thread.enabled=false;target.thread.custom_profile_diameter=true;target.thread.profile_diameter=1.5;
        target.thread.nominal_diameter=1.5;target.thread.pitch=.4;target.thread.length_forward=3;target.thread.bore_length=3;
        target.thread.chamfer_enabled=false;target.hole.drill_point_enabled=false;
        target.placement.rotation_x=target.placement.absolute_rotation_x=90;
        return target;
    }
    if(kind==4) {
        auto target=document::PartDocument::create_sketch_container();target.feature_kind=document::FeatureKind::DerivedCopy;
        target.derived_copy.source_ids={source};target.derived_copy.reference.owner_id=target.id+":origin";
        target.derived_copy.reference.semantic_key="origin:plane:xy";
        target.placement.rotation_y=target.placement.absolute_rotation_y=90;
        return target;
    }
    auto sketch=sketcher::Sketch::create_default();auto target=document::PartDocument::create_feature_container(sketch.id);
    target.feature.type=kind==2?document::FeatureType::Plane:document::FeatureType::Point;
    sketch.owner_container_id=target.id;part.sketches.push_back(sketch);return target;
}
void history(const kernel::OcctKernel& kernel,unsigned kind,bool body) {
    auto part=document::PartDocument::create_default();auto source=test::rectangular_feature(part,{20,12,8});
    part.history={source};
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
    const auto& g=calculated.back().mesh.original_references;
    std::vector<document::ConstructionReference> refs;
    const auto face=std::ranges::find_if(g.triangle_references,[&](const auto& f){return f.owner_id==source.id && f.surface &&
        f.surface->kind==kernel::SurfaceGeometry::Kind::Plane && std::abs(f.surface->origin.z-4)<1e-8 && std::abs(f.surface->axis.z)>.999;});
    check(face!=g.triangle_references.end(),"Top face absent");
    refs.push_back({face->instance_path,face->owner_id,face->semantic_key,0,true,"position_only"});
    for(unsigned direction=0;direction<2;++direction) {
        const auto edge=std::ranges::find_if(g.edges,[&](const auto& e){const auto m=kernel::edge_midpoint(e);return e.reference.owner_id==source.id && m &&
            std::abs(m->position.z-4)<1e-8 && std::abs(m->position.x-(direction?-10:0))<1e-8 && std::abs(m->position.y-(direction?0:-6))<1e-8;});
        check(edge!=g.edges.end(),"Authored top edge absent");
        refs.push_back({edge->reference.instance_path,edge->reference.owner_id,edge->reference.semantic_key});
        check(document::set_placement_perpendicular_distance(refs.back(),refs,g,{-6,-1,4}),"History distance entry failed");
    }
    auto target=make_target(part,kind,source.id);target.placement.x=-6;target.placement.y=-1;target.placement.z=4;target.placement.references=refs;
    part.history.push_back(target);
    if(body) {
        document::BodyHistoryGraph graph;const auto id=graph.create_body("Distance history");
        graph.insert({document::PartHistoryKind::Feature,source.id});graph.insert({document::PartHistoryKind::Feature,target.id});
        auto placed=*graph.find(id);placed.scope.placement.x=100;placed.scope.placement.rotation_z=27;
        graph.update_body(placed);part.set_body_history(graph);
    }
    calculated=workspace::calculate_part_with_resolved_references(kernel,part);
    check(calculated.back().calculation_errors.empty(),"Initial Distance history failed");
    document::DocumentSession session(part,calculated);
    for(double shift:{3.,11.,-7.}) {
        auto next=session.document();auto* s=next.find_container(source.id);
        s->placement.x=shift;const double angle=shift*3;
        s->placement.rotation_z=s->placement.absolute_rotation_z=angle;
        test::resize_rectangular_feature(next,*s,{20+std::abs(shift),12,8});
        auto* t=next.find_container(target.id);t->placement.references[1].offset=5+shift*.1;
        const auto previous=session.calculated_boundaries();auto current=workspace::calculate_part_with_resolved_references(kernel,next,&previous);
        if(!current.back().calculation_errors.empty())std::cerr<<"kind="<<kind<<" body="<<body<<" shift="<<shift<<'\n';
        check(current.back().calculation_errors.empty(),"Distance history edit failed");
        if(kind==3||kind==5) {
            const double expected=(20+std::abs(shift))*12*8-3*std::numbers::pi*.75*.75;
            near(test::measured_volume(kernel,current.back()),expected);
        }
        const auto p=next.find_container(target.id)->placement;
        check(p.reference_valid,"Distance history reference invalid");
        for(unsigned i=0;i<3;++i)check(p.references[i].owner_id==refs[i].owner_id&&p.references[i].semantic_key==refs[i].semantic_key,"Distance history lost authored identity");
        const double a=angle*std::numbers::pi/180.,x=-10-std::abs(shift)*.5+4,y=-6+5+shift*.1;
        near(p.x,shift+x*std::cos(a)-y*std::sin(a));near(p.y,x*std::sin(a)+y*std::cos(a));near(p.z,4);
        if(kind==4) {
            const auto& plane=next.find_container(target.id)->derived_copy.resolved_plane;
            near((plane.point.x-p.x)*plane.normal.x+(plane.point.y-p.y)*plane.normal.y+(plane.point.z-p.z)*plane.normal.z,0);
        }
        session.commit(next,current);check(session.undo()&&session.redo(),"Distance edit lacks Undo/Redo");
        check(session.document().find_container(target.id)->placement==p,"Distance Undo/Redo changed its frame or side");
        const auto file=std::filesystem::temp_directory_path()/("zima-distance-"+target.id+".prtz");
        next.save(file,current);std::vector<kernel::BodyResult> loaded;
        auto reopened=document::PartDocument::load(file,&loaded);std::filesystem::remove(file);
        check(reopened.find_container(target.id)->placement==p,"Distance native file changed its definition");
        auto cold=reopened;const auto fresh=workspace::calculate_part_with_resolved_references(kernel,cold);
        check(fresh.back().calculation_errors.empty(),"Cold Distance history failed");
        near(cold.find_container(target.id)->placement.x,p.x);near(cold.find_container(target.id)->placement.y,p.y);
        session=document::DocumentSession(std::move(reopened),std::move(loaded));
    }
    const auto valid=session.document();const auto retained=valid.find_container(target.id)->placement;
    auto broken=valid;broken.find_container(target.id)->placement.references[1].semantic_key="missing-distance-source";
    const auto previous=session.calculated_boundaries();auto failed=workspace::calculate_part_with_resolved_references(kernel,broken,&previous);
    const auto p=broken.find_container(target.id)->placement;check(!p.reference_valid,"Missing Distance support accepted");
    near(p.x,retained.x);near(p.y,retained.y);near(p.z,retained.z);near(p.rotation_y,retained.rotation_y);
    std::vector<kernel::BodyResult> cache;broken=document::PartDocument::from_serialized(broken.serialized(failed),&cache);
    check(broken.find_container(target.id)->placement==p,"Broken Distance frame changed on reopen");
    broken.find_container(target.id)->placement.references=retained.references;
    failed=workspace::calculate_part_with_resolved_references(kernel,broken,&cache);
    check(broken.find_container(target.id)->placement.reference_valid&&failed.back().calculation_errors.empty(),"Distance replacement did not repair history");
    std::cout<<"PASS history kind="<<kind<<" Body="<<body<<": source/offset edits, Undo/Redo, native file, cold calculation, loss/repair.\n";
}
}
int main(){try{kernel::OcctKernel kernel;for(unsigned kind=0;kind<6;++kind)for(bool body:{false,true})history(kernel,kind,body);return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
