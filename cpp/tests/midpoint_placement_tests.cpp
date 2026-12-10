#include "profile_solid_fixture.hpp"
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include "placement_index_reference.hpp"
#include <zima/workspace/model_calculation.hpp>
#include <iostream>
#include <stdexcept>
#include <source_location>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,const std::source_location where=std::source_location::current()) {
    if(!std::isfinite(a)||std::abs(a-b)>=1e-8)throw std::runtime_error("Midpoint equation at line "+
        std::to_string(where.line())+": expected "+std::to_string(b)+", got "+std::to_string(a));
}
document::ConstructionReference reference(const kernel::ViewerEdge& edge) {
    const auto point=kernel::edge_midpoint_reference(edge.reference);
    return {point.instance_path,point.owner_id,point.semantic_key};
}
void mathematics() {
    kernel::ViewerReferenceGeometry geometry;
    kernel::ViewerEdge edge;edge.reference={"source","segment:authored","occurrence/second"};
    edge.exact_spline=kernel::BSplineGeometry{1,{{-10,2,7},{30,14,-3}},{0,0,1,1},{1,4}};
    // Deliberately unrelated display samples must not affect the answer.
    edge.points={{800,900,1000},{810,920,1030}};geometry.edges={edge};
    const auto ref=reference(edge);
    document::Placement placement;placement.references={ref};placement.rotation_z=23;placement.absolute_rotation_z=23;
    const auto count=kernel::body_calculation_count.load();
    for(bool reverse:{false,true}) {
        if(reverse)std::reverse(geometry.edges[0].exact_spline->poles.begin(),geometry.edges[0].exact_spline->poles.end());
        check(document::resolve_placement(placement,geometry),"Direct exact midpoint did not resolve");
        near(placement.x,10);near(placement.y,8);near(placement.z,2);near(placement.rotation_z,23);
        check(document::point_constraint_remaining_dof(placement.references,geometry,{placement.x,placement.y,placement.z})==0,
            "Midpoint must constrain all translation degrees of freedom");
        check(document::orientation_constraint_remaining_dof(placement.references,geometry,true)==3,
            "A first midpoint must not impose an orientation");
        document::PlacementReferenceGeometryIndex index(geometry,{ref});
        check(index.contains(ref),"Reference index omitted midpoint");
        const test::ReferencePlacementGeometryIndex baseline(geometry,{ref});
        check(baseline.contains(ref)&&document::serialize_viewer_reference_geometry(index.select({ref})).dump()==
            document::serialize_viewer_reference_geometry(baseline.select({ref})).dump(),
            "Hash index changed the exact midpoint or its identity");
        auto indexed=placement;check(document::resolve_placement(indexed,index.select({ref})),"Selected midpoint packet failed");
        check(indexed==placement,"Indexed midpoint changed placement");
    }
    const auto retained=placement;
    geometry.edges[0].reference.instance_path="another-occurrence";
    check(!document::resolve_placement(placement,geometry)&&!placement.reference_valid,"Wrong occurrence accepted");
    near(placement.x,retained.x);near(placement.y,retained.y);near(placement.z,retained.z);
    geometry.edges={edge};geometry.edges[0].exact_spline.reset();
    check(!kernel::edge_midpoint(geometry.edges[0]),"Display chords became exact line geometry");
    geometry.edges={edge};geometry.edges[0].infinite=true;
    check(!kernel::edge_midpoint(geometry.edges[0]),"An unbounded line acquired a midpoint");
    geometry.edges={edge};geometry.edges[0].exact_spline->poles[1]=geometry.edges[0].exact_spline->poles[0];
    check(!kernel::edge_midpoint(geometry.edges[0]),"Degenerate segment accepted");
    geometry.edges={edge,edge};geometry.edges[1].exact_spline->poles[1].x+=8;
    check(!kernel::find_edge_midpoint(geometry,ref),"Ambiguous trimmed descendants accepted");
    geometry.edges={edge,edge};geometry.edges[1].exact_spline->poles[0].x-=8;
    geometry.edges[1].exact_spline->poles[1].x+=8;
    check(!kernel::find_edge_midpoint(geometry,ref),"Different segments sharing a center accepted");
    kernel::append_edge_midpoints(geometry);check(geometry.points.empty(),"Ambiguous midpoint offered");
    geometry.edges={edge,edge};std::reverse(geometry.edges[1].exact_spline->poles.begin(),geometry.edges[1].exact_spline->poles.end());
    kernel::append_edge_midpoints(geometry);check(geometry.points.size()==1,"Reversed duplicate midpoint not deduplicated");
    check(kernel::body_calculation_count.load()==count,"Midpoint resolution invoked the solid kernel");
}
document::HistoryContainer point_feature(document::PartDocument& part) {
    auto sketch=sketcher::Sketch::create_default();
    auto point=document::PartDocument::create_feature_container(sketch.id);
    point.feature.type=document::FeatureType::Point;sketch.owner_container_id=point.id;
    part.sketches.push_back(sketch);return point;
}
void history(const kernel::OcctKernel& kernel,bool sketch_source,unsigned target_kind,bool in_body) {
    auto part=document::PartDocument::create_default();
    auto source=test::rectangular_feature(part,{20,12,8});
    if(sketch_source) {
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_segment(0,0,20,12));
        source=document::PartDocument::create_feature_container(sketch.id);source.feature.type=document::FeatureType::Sketch;
        sketch.owner_container_id=source.id;part.sketches.push_back(sketch);
    }
    auto target=target_kind==1?test::rectangular_feature(part,{2,2,2}):
        target_kind==0?point_feature(part):document::PartDocument::create_sketch_container();
    if(target_kind==2) {
        target.feature_kind=document::FeatureKind::DerivedCopy;
        target.derived_copy.source_ids={source.id};
        target.derived_copy.reference.owner_id=target.id+":origin";
        target.derived_copy.reference.semantic_key="origin:plane:xy";
        target.placement.rotation_y=target.placement.absolute_rotation_y=90;
    }
    part.history={source,target};
    if(in_body) {
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Midpoint history");
        graph.insert({document::PartHistoryKind::Feature,source.id});graph.insert({document::PartHistoryKind::Feature,target.id});
        auto placed=*graph.find(body);placed.scope.placement.x=100;placed.scope.placement.rotation_z=27;
        graph.update_body(placed);part.set_body_history(graph);
    }
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
    kernel::ViewerReferenceGeometry geometry;
    if(!sketch_source) {
        const auto& packet=in_body?calculated.back().body_boundaries.begin()->second.back():calculated.back();
        geometry=packet.mesh.original_references;
    }
    if(sketch_source) {
        const auto sketch=std::ranges::find(part.sketches,source.feature.sketch_id,&sketcher::Sketch::id);
        geometry=sketch->placement_reference_geometry();
    }
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& value) {
        const auto midpoint=kernel::edge_midpoint(value);
        return midpoint&&(sketch_source?value.reference.semantic_key.starts_with("segment:"):
            value.reference.owner_id==source.id&&std::abs(midpoint->position.x)<1e-8&&
            std::abs(midpoint->position.y-6)<1e-8&&std::abs(midpoint->position.z-4)<1e-8);
    });
    check(edge!=geometry.edges.end(),"Exact fixture segment missing");
    const auto ref=reference(*edge);part.history.back().placement.references={ref};
    calculated=workspace::calculate_part_with_resolved_references(kernel,part,&calculated);
    check(calculated.back().calculation_errors.empty(),"Initial midpoint history failed");
    document::DocumentSession session(part,calculated);
    for(const double shift:{3.,11.,-7.}) {
        auto next=session.document();next.find_container(source.id)->placement.x=shift;
        const double degrees=shift*3;
        next.find_container(source.id)->placement.rotation_z=degrees;
        next.find_container(source.id)->placement.absolute_rotation_z=degrees;
        if(sketch_source) {
            auto sketch=std::ranges::find(next.sketches,source.feature.sketch_id,&sketcher::Sketch::id);
            sketch->find_point(sketch->segments.front().second_point_id)->x=20+2*shift;
        } else test::resize_rectangular_feature(next,*next.find_container(source.id),{20,12,8+2*std::abs(shift)});
        const auto previous=session.calculated_boundaries();
        auto current=workspace::calculate_part_with_resolved_references(kernel,next,&previous);
        check(current.back().calculation_errors.empty(),"Midpoint regeneration failed");
        const auto p=next.find_container(target.id)->placement;
        check(p.reference_valid&&p.references==std::vector{ref},"Midpoint identity lost through history");
        const double radians=degrees*std::acos(-1.)/180.;
        near(p.x,shift+(sketch_source?10+shift:0)*std::cos(radians)-6*std::sin(radians));
        near(p.y,(sketch_source?10+shift:0)*std::sin(radians)+6*std::cos(radians));near(p.z,sketch_source?0:4+std::abs(shift));
        if(target_kind==2) {
            const auto& plane=next.find_container(target.id)->derived_copy.resolved_plane;
            // A plane's stored point may be a corner of its reference patch.
            // Its locus must contain the exact midpoint, independently of
            // that arbitrary in-plane representative.
            near((plane.point.x-p.x)*plane.normal.x+(plane.point.y-p.y)*plane.normal.y+
                 (plane.point.z-p.z)*plane.normal.z,0);
            near(std::abs(plane.normal.x),1);near(plane.normal.y,0);near(plane.normal.z,0);
        }
        session.commit(next,current);check(session.undo()&&session.redo(),"Midpoint edit lacks Undo/Redo");
        check(session.document().find_container(target.id)->placement==p,"Undo/Redo changed midpoint frame");
        std::vector<kernel::BodyResult> reopened;
        next=document::PartDocument::from_serialized(next.serialized(current),&reopened);
        check(next.find_container(target.id)->placement==p,"Native reopen changed midpoint reference");
        session=document::DocumentSession(std::move(next),std::move(reopened));
    }
    const auto valid=session.document();
    const auto retained=valid.find_container(target.id)->placement;
    for(bool removed:{false,true}) {
        auto broken=valid;
        if(removed)broken.find_container(target.id)->placement.references.front().semantic_key="midpoint:edge:7:missing";
        else broken.find_container(source.id)->suppressed=true;
        const auto previous=session.calculated_boundaries();
        auto failed=workspace::calculate_part_with_resolved_references(kernel,broken,&previous);
        const auto p=broken.find_container(target.id)->placement;
        check(!p.reference_valid,"Missing midpoint source accepted");
        near(p.x,retained.x);near(p.y,retained.y);near(p.z,retained.z);
        near(p.rotation_x,retained.rotation_x);near(p.rotation_y,retained.rotation_y);near(p.rotation_z,retained.rotation_z);
        std::vector<kernel::BodyResult> cache;
        broken=document::PartDocument::from_serialized(broken.serialized(failed),&cache);
        check(broken.find_container(target.id)->placement==p,"Broken midpoint frame changed after reopen");
        broken.find_container(source.id)->suppressed=false;
        broken.find_container(target.id)->placement.references={ref};
        failed=workspace::calculate_part_with_resolved_references(kernel,broken,&cache);
        check(broken.find_container(target.id)->placement.reference_valid&&failed.back().calculation_errors.empty(),
            "Replacing a missing midpoint did not repair its dependent");
    }
}
}
#include "midpoint_inventory_contract.inc"
int main(){try {
    midpoint_inventory_contract();mathematics();kernel::OcctKernel kernel;
    for(bool sketch:{false,true})for(bool material:{false,true})for(bool body:{false,true})history(kernel,sketch,material,body);
    for(bool body:{false,true})history(kernel,false,2,body);
    std::cout<<"Exact segment midpoints: equations, occurrence identity, degeneracy, native/solid supports, Point/Extrusion/Mirror, Body frames, repeated edits, Undo/Redo and reopen passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
