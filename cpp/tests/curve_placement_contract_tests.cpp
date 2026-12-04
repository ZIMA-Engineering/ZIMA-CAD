#include "profile_command_fixture.hpp"
#include <zima/workspace/profile_operations.hpp>
#include "profile_solid_fixture.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include "placement_index_reference.hpp"
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/kernel/curve_constraints.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/sketcher/sketch.hpp>
#include <zima/command_host/host.hpp>
#include <zima/workspace/primitive_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/sketch_properties.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/document_copy_json.hpp>
#include <chrono>
#include <iostream>
#include <numbers>
#include <source_location>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-6,
    const std::source_location location=std::source_location::current()) {
    if(!std::isfinite(a)||std::abs(a-b)>tolerance) {
        throw std::runtime_error("Line "+std::to_string(location.line())+": expected "+
            std::to_string(b)+", got "+std::to_string(a));
    }
}
double length(kernel::Vec3 v){return std::hypot(v.x,v.y,v.z);}
kernel::Vec3 front(const document::Placement& p) {
    const double r=std::numbers::pi/180,cx=std::cos(p.rotation_x*r),sx=std::sin(p.rotation_x*r),
        cy=std::cos(p.rotation_y*r),sy=std::sin(p.rotation_y*r),cz=std::cos(p.rotation_z*r),sz=std::sin(p.rotation_z*r);
    return {cz*sy*sx-sz*cx,sz*sy*sx+cz*cx,cy*sx};
}
kernel::Vec3 top(const document::Placement& p) {
    const double r=std::numbers::pi/180,cx=std::cos(p.rotation_x*r),sx=std::sin(p.rotation_x*r),
        cy=std::cos(p.rotation_y*r),sy=std::sin(p.rotation_y*r),cz=std::cos(p.rotation_z*r),sz=std::sin(p.rotation_z*r);
    return {cz*sy*cx+sz*sx,sz*sy*cx-cz*sx,cy*cx};
}
bool indexed_resolve(document::Placement& p,const kernel::ViewerReferenceGeometry& g) {
    auto full=p;
    const bool expected=document::resolve_placement(full,g);
    document::PlacementReferenceGeometryIndex index(g);
    const auto selected=index.select(p.references);
    const auto bounded=document::PlacementReferenceGeometryIndex(g,p.references).select(p.references);
    const auto baseline=test::ReferencePlacementGeometryIndex(g).select(p.references);
    const auto baseline_bounded=test::ReferencePlacementGeometryIndex(g,p.references).select(p.references);
    check(document::serialize_viewer_reference_geometry(selected).dump()==
        document::serialize_viewer_reference_geometry(baseline).dump() &&
        document::serialize_viewer_reference_geometry(bounded).dump()==
        document::serialize_viewer_reference_geometry(baseline_bounded).dump(),
        "Hashed curve index differs from the ordered baseline");
    check(document::serialize_viewer_reference_geometry(selected).dump()==
        document::serialize_viewer_reference_geometry(bounded).dump(),
        "Requested-reference index changed exact geometry, order or signed metadata");
    const bool actual=document::resolve_placement(p,selected);
    check(actual==expected && nlohmann::json(p).dump()==nlohmann::json(full).dump(),"Indexed solver changed placement or signed side");
    kernel::BodyResult complete_dimensions,selected_dimensions;
    complete_dimensions.mesh.dimensions=document::container_placement_dimensions("placement-dimension-check",p,g);
    selected_dimensions.mesh.dimensions=document::container_placement_dimensions("placement-dimension-check",p,selected);
    check(document::serialize_body_result(complete_dimensions,false).dump()==
          document::serialize_body_result(selected_dimensions,false).dump(),
          "Selected curve supports changed placement dimension geometry, values or identity");
    const kernel::Vec3 origin{p.x,p.y,p.z};
    check(document::point_constraint_remaining_dof(p.references,g,origin)==
          document::point_constraint_remaining_dof(p.references,selected,origin),"Indexed position degrees of freedom differ");
    check(document::orientation_constraint_remaining_dof(p.references,g,true,origin)==
          document::orientation_constraint_remaining_dof(p.references,selected,true,origin),"Indexed orientation degrees of freedom differ");
    check(nlohmann::json(document::placement_solution_branches(p,g)).dump()==
          nlohmann::json(document::placement_solution_branches(p,selected)).dump(),"Indexed solution branches differ");
    for(const auto& ref:p.references) {
        const auto a=document::measure_placement_reference_offset(ref,g,origin);
        const auto b=document::measure_placement_reference_offset(ref,selected,origin);
        check(a==b && (!a || std::signbit(*a)==std::signbit(*b)),"Indexed measurement or signed zero differs");
    }
    return actual;
}
void point_circle_parallel_plane() {
    for(bool rotated:{false,true})for(bool reversed:{false,true})for(bool flip:{false,true}) {
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_circle(0,0,10));
        if(rotated){sketch.owner_container_id="rotated-circle";sketch.resolved_origin={4,8,12};sketch.resolved_x_axis={0,1,0};sketch.resolved_y_axis={0,0,1};sketch.resolved_normal={1,0,0};}
        auto geometry=sketch.placement_reference_geometry();
        auto plane=std::make_shared<kernel::SurfaceGeometry>();
        plane->origin=rotated?kernel::Vec3{1,8,12}:kernel::Vec3{0,0,-3};
        plane->axis=rotated?kernel::Vec3{1,0,0}:kernel::Vec3{0,0,1};
        plane->radial=rotated?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0};plane->reversed=reversed;
        geometry.triangle_references.push_back({"plane","face","instance",plane});
        const auto vertex=static_cast<std::uint32_t>(geometry.vertices.size());
        geometry.vertices.insert(geometry.vertices.end(),rotated
            ? std::initializer_list<kernel::Vec3>{{1,8,12},{1,9,12},{1,8,13}}
            : std::initializer_list<kernel::Vec3>{{0,0,-3},{1,0,-3},{0,1,-3}});
        geometry.triangles.insert(geometry.triangles.end(),{vertex,vertex+1,vertex+2});
        const auto edge=geometry.edges.front().reference;
        document::Placement p;p.x=rotated?4:10;p.y=rotated?18:0;p.z=rotated?12:0;
        p.references={{{},edge.owner_id,edge.semantic_key},{"instance","plane","face",6,true,"top",true,false,flip}};
        const auto original=p.references;
        auto strict=p;check(!indexed_resolve(strict,geometry),"Ordinary placement lost strict plane distance");
        const auto derived=document::point_circle_plane_offsets(p.references,geometry);
        check(derived[1].has_value(),"Parallel circle plane not recognized");near(*derived[1],reversed?-3:3);
        check(document::resolve_point_placement(p,geometry),"Derived circle plane rejected Point");
        near(p.references[1].offset,6);check(p.references[1].flip==flip,"Plane orientation side changed");
        auto doc=document::PartDocument::create_default();
        auto point=document::PartDocument::create_feature_container(sketch.id);point.feature.type=document::FeatureType::Point;
        point.placement=p;doc.history.push_back(point);doc.resolve_constructions(geometry);
        check(doc.find_container(point.id)->placement.reference_valid,"Point history did not use derived plane");
        check(!workspace::assign_placement_dimension(point,geometry,"reference_offset:1",42),"Derived offset editable through dimension/CLI");
        near(point.placement.references[1].offset,6);
        if(!workspace::assign_placement_dimension(point,geometry,rotated?"z":"y",rotated?16:4))
            throw std::runtime_error("Free circular coordinate stopped working rotated="+std::to_string(rotated)+" reversed="+std::to_string(reversed)+" flip="+std::to_string(flip)+" placement="+nlohmann::json(point.placement).dump());
        near(point.placement.references[1].offset,6);
        auto restored=nlohmann::json(p).get<document::Placement>();
        near(restored.references[1].offset,6);
        const auto old_origin=plane->origin;
        plane->origin=rotated?kernel::Vec3{4,8,12}:kernel::Vec3{};
        for(double zero:{0.,-0.}) {
            auto at_zero=p;at_zero.references[1].offset=zero;
            const auto offsets=document::point_circle_plane_offsets(at_zero.references,geometry);
            check(offsets[1] && std::signbit(*offsets[1])==std::signbit(zero),"Derived zero lost side");
            check(document::resolve_point_placement(at_zero,geometry) && std::signbit(at_zero.references[1].offset)==std::signbit(zero),"Point solving changed authored signed zero");
        }
        plane->origin=old_origin;
        plane->axis=rotated?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0};
        plane->radial=rotated?kernel::Vec3{0,0,1}:kernel::Vec3{0,1,0};
        check(!document::point_circle_plane_offsets(restored.references,geometry)[1],"Tilted plane remained derived");
        check(document::resolve_point_placement(restored,geometry),"Authored offset not restored after tilt");
        near(rotated?restored.y-8:restored.x,reversed?-6:6);
        restored.references[1].offset=30;
        check(!document::resolve_point_placement(restored,geometry),"Impossible tilted plane was accepted");
        plane->axis=rotated?kernel::Vec3{1,0,0}:kernel::Vec3{0,0,1};
        plane->radial=rotated?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0};
        check(document::resolve_point_placement(restored,geometry),"Returning to parallel did not recover");
        near(restored.references[1].offset,30);
        auto other=sketcher::Sketch::create_default();static_cast<void>(other.add_ellipse(0,0,10,0,0,5));
        auto eg=other.placement_reference_geometry();eg.triangle_references=geometry.triangle_references;
        restored.references[0].owner_id=eg.edges.front().reference.owner_id;restored.references[0].semantic_key=eg.edges.front().reference.semantic_key;
        check(!document::point_circle_plane_offsets(restored.references,eg)[1],"Ellipse incorrectly opted into Point circle policy");
    }
}
void curve_matrix() {
    for(bool transformed:{false,true}) {
        auto s=sketcher::Sketch::create_default();
        const std::vector<std::string> ids{s.add_segment(-10,2,15,8),s.add_circle(0,0,10),
            s.add_arc(0,0,10,0,0,10),s.add_ellipse(0,0,15,0,0,4),
            s.add_elliptical_arc(0,0,15,0,0,4,15,0,0,4),
            s.add_bspline({{-10,0},{-5,12},{4,-6},{15,3}})};
        if(transformed){s.resolved_origin={17,-9,4};s.resolved_x_axis={0,1,0};s.resolved_y_axis={0,0,1};s.resolved_normal={1,0,0};}
        auto g=s.placement_reference_geometry();
        for(const auto& edge:g.edges)for(double t:{.13,.43,.87})for(bool flip:{false,true}) {
            const auto p=kernel::bspline_value(*edge.exact_spline,t),d=kernel::bspline_derivative(*edge.exact_spline,t);
            g.points.push_back({p,{"anchor","point",{}}});
            document::Placement placed;placed.absolute_rotation_y=37;
            placed.references={{{},"anchor","point"},{{},s.id,edge.reference.semantic_key,0,false,"direction",true,true,flip}};
            check(indexed_resolve(placed,g),"Curve/tangent matrix failed");
            near(placed.x,p.x);near(placed.y,p.y);near(placed.z,p.z);
            const auto normal=front(placed);
            near((normal.x*d.x+normal.y*d.y+normal.z*d.z)/length(d),flip?-1:1);
            check(document::point_constraint_remaining_dof(placed.references,g)==0,"Fixed curve anchor left translation free");
            check(document::orientation_constraint_remaining_dof(placed.references,g,true,p)==1,"One tangent did not leave one rotation");
            auto free=placed.references;free.erase(free.begin());free.front().orientation_only=false;
            check(document::point_constraint_state(free,g,p).remaining_dof==1,"Curve did not leave one position DOF");
            // Display tessellation cannot move a point or replace its tangent.
            // Exercise both the direct edge and the aggregate route contract.
            for(bool route:{false,true})for(int display=0;display<3;++display) {
                auto changed=g;
                // Other matrix curves share endpoints but are unrelated test
                // supports. A route through that branched set is ambiguous.
                if(route)std::erase_if(changed.edges,[&](const auto& value){return value.reference!=edge.reference;});
                auto& sampled=*std::ranges::find_if(changed.edges,[&](const auto& value){return value.reference==edge.reference;});
                sampled.points=display==0?std::vector<kernel::Vec3>{{100,200,300},{101,201,301}}:
                    display==1?std::vector<kernel::Vec3>{p,p,p}:std::vector<kernel::Vec3>{{-999,0,0},{0,-999,0},{0,0,-999}};
                changed=document::load_viewer_reference_geometry(document::serialize_viewer_reference_geometry(changed));
                auto attached=placed;
                if(route)attached.references.back().semantic_key=kernel::placement_route_key(edge.reference.semantic_key);
                if(!indexed_resolve(attached,changed))throw std::runtime_error(
                    "Display samples invalidated exact curve contact: key="+edge.reference.semantic_key+
                    " route="+std::to_string(route)+" display="+std::to_string(display)+" t="+std::to_string(t));
                near(attached.x,placed.x);near(attached.y,placed.y);near(attached.z,placed.z);
                near(front(attached).x,normal.x);near(front(attached).y,normal.y);near(front(attached).z,normal.z);
                attached.references={attached.references.back()};attached.references.front().orientation_only=false;
                check(indexed_resolve(attached,changed),"Display samples invalidated free exact curve placement");
                near(attached.x,p.x);near(attached.y,p.y);near(attached.z,p.z);
            }
            g.points.pop_back();
        }
    }
}
void surface_placement() {
    kernel::ViewerReferenceGeometry g;
    auto surface=std::make_shared<kernel::SurfaceGeometry>();
    surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;
    surface->origin={3,-2,7};surface->radius=5;surface->axial_min=0;surface->axial_max=20;
    // Deliberately unrelated displayed triangle: analytical geometry owns
    // the constraint, including outside the face's axial trim.
    g.vertices={{100,0,0},{100,1,0},{100,0,1}};g.triangles={0,1,2};
    g.triangle_references.push_back({"source","face",{},surface});
    document::ConstructionReference ref{{},"source","face",0,true,"front",true};
    for(bool reversed:{false,true})for(bool flip:{false,true})for(double offset:{0.0,-0.0,2.0,-2.0}) {
        surface->reversed=reversed;ref.flip=flip;ref.offset=offset;
        document::Placement p;p.x=3;p.y=8;p.z=50;p.references={ref};
        check(indexed_resolve(p,g),"Cylinder placement failed");
        near(p.x,3);near(p.y,-2+5+(reversed?-offset:offset));near(p.z,50);
        near(front(p).y,reversed!=flip?-1:1);
        check(document::point_constraint_remaining_dof(p.references,g,{p.x,p.y,p.z})==2,"Surface must leave two translations");
        check(document::orientation_constraint_remaining_dof(p.references,g,true,{p.x,p.y,p.z})==1,"Surface must leave one rotation");
        p.x=13;p.y=-2;
        check(indexed_resolve(p,g),"Cylinder movement failed");
        near(front(p).x,reversed!=flip?-1:1);
        auto encoded=nlohmann::json(p);auto restored=encoded.get<document::Placement>();
        check(restored.references==p.references,"Surface side or mode lost in JSON");
        check(std::signbit(restored.references[0].offset)==std::signbit(offset),"Signed zero lost");
    }
    surface->reversed=false;ref.flip=false;ref.offset=0;ref.use_axis=true;ref.supports_offset=false;
    document::Placement p;p.x=100;p.y=40;p.z=50;p.references={ref};
    check(indexed_resolve(p,g),"Cylinder axis placement failed");
    near(p.x,3);near(p.y,-2);near(p.z,50);near(front(p).z,1);
    check(document::point_constraint_remaining_dof(p.references,g,{p.x,p.y,p.z})==1,"Axis must leave one translation");
    check(nlohmann::json(p).get<document::Placement>().references[0].use_axis,"Axis mode lost");
    auto plane=std::make_shared<kernel::SurfaceGeometry>();plane->origin={3,-2,0};plane->axis={1,0,0};plane->radial={0,1,0};
    g.triangle_references.push_back({"plane","face",{},plane});g.triangles.insert(g.triangles.end(),{0,1,2});
    ref.use_axis=false;ref.supports_offset=true;p.references={ref,{{},"plane","face",0,true}};
    p.x=8;p.y=-2;
    check(indexed_resolve(p,g),"Cylinder/plane intersection failed at singular initial tangent");
    near(p.x,3);near(std::hypot(p.x-3,p.y+2),5);near(p.z,50);
    const auto valid=p;plane->origin.x=30;
    check(!indexed_resolve(p,g),"Contradictory surface references were accepted");
    near(p.x,valid.x);near(p.y,valid.y);near(p.z,valid.z);
    g.triangle_references.pop_back();g.triangles.resize(3);
    surface->kind=kernel::SurfaceGeometry::Kind::Cone;surface->semi_angle=std::atan(.5);
    ref.use_axis=false;ref.supports_offset=true;p.references={ref};p.x=13;p.y=-2;p.z=17;
    check(indexed_resolve(p,g),"Cone placement failed");
    near(std::hypot(p.x-3,p.y+2),5+.5*(p.z-7));
    const auto cone_normal=front(p);near(cone_normal.x,1/std::sqrt(1.25));near(cone_normal.z,-.5/std::sqrt(1.25));
    g.triangle_references[0].surface.reset();
    g.vertices.insert(g.vertices.end(),{{0,0,0},{1,0,0},{0,1,0}});
    g.triangles.insert(g.triangles.end(),{3,4,5});g.triangle_references.push_back({"source","face",{}});
    const auto retained=p;
    check(!indexed_resolve(p,g),"Display triangles supplied a mathematical surface constraint");
    near(p.x,retained.x);near(p.y,retained.y);near(p.z,retained.z);
    near(p.rotation_x,retained.rotation_x);near(p.rotation_y,retained.rotation_y);near(p.rotation_z,retained.rotation_z);
    auto support=std::make_shared<kernel::ExactSurface>();support->kind=kernel::ExactSurface::Kind::Plane;
    auto exact=std::make_shared<kernel::ExactSurfaceGeometry>();exact->support=support;
    exact->u_min=exact->v_min=0;exact->u_max=exact->v_max=1;
    exact->trim_loops={{{1,{{0,0,0},{1,0,0}},{0,0,1,1},{1,1}},
                       {1,{{1,0,0},{0,1,0}},{0,0,1,1},{1,1}},
                       {1,{{0,1,0},{0,0,0}},{0,0,1,1},{1,1}}}};
    g.triangle_references[0].exact_surface=exact;
    check(indexed_resolve(p,g),"Exact trimmed general surface cannot resolve");
    check(p.x>=0&&p.y>=0&&p.x+p.y<=1+1e-7&&std::abs(p.z)<1e-7,
        "General surface contact escaped its exact trim");
    const auto mathematical=p;
    for(auto& vertex:g.vertices){vertex.x+=100;vertex.y-=70;vertex.z+=200;}
    check(indexed_resolve(p,g),"Display tessellation invalidated the exact surface");
    near(p.x,mathematical.x);near(p.y,mathematical.y);near(p.z,mathematical.z);
    near(front(p).x,0);near(front(p).y,0);near(front(p).z,1);
}
void solution_branches() {
    for(bool ellipse:{false,true})for(bool rotated:{false,true}) {
        auto sketch=sketcher::Sketch::create_default();
        if(ellipse)static_cast<void>(sketch.add_ellipse(0,0,10,0,0,5));else static_cast<void>(sketch.add_circle(0,0,10));
        if(rotated){sketch.owner_container_id="rotated-source";sketch.resolved_origin={4,8,12};sketch.resolved_x_axis={0,1,0};sketch.resolved_y_axis={0,0,1};sketch.resolved_normal={1,0,0};}
        auto geometry=sketch.placement_reference_geometry();
        auto plane=std::make_shared<kernel::SurfaceGeometry>();
        plane->origin=rotated?kernel::Vec3{4,8,12}:kernel::Vec3{};
        plane->axis=rotated?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0};
        geometry.triangle_references.push_back({"plane","face",{},plane});
        const auto& edge=geometry.edges.front();
        for(bool reverse:{false,true})for(int side:{-1,1}) {
            document::Placement p;p.x=rotated?4:6;p.y=rotated?14:side*(ellipse?4:8);p.z=rotated?12+side*(ellipse?4:8):0;
            p.references={{{},edge.reference.owner_id,edge.reference.semantic_key},{{},"plane","face",6,true}};
            if(reverse)std::reverse(p.references.begin(),p.references.end());
            if(!indexed_resolve(p,geometry))throw std::runtime_error("Conic branch did not resolve: ellipse="+std::to_string(ellipse)+" rotated="+std::to_string(rotated)+" reverse="+std::to_string(reverse)+" side="+std::to_string(side)+" refs="+nlohmann::json(p.references).dump());
            near(rotated?p.z-12:p.y,side*(ellipse?4:8));
            auto& planar=p.references[reverse?0:1];auto& curved=p.references[reverse?1:0];
            check(curved.solution_branch!=0,"Conic branch was not persisted");
            const auto branch=curved.solution_branch;
            auto document=document::PartDocument::create_default();
            auto owned=sketcher::Sketch::create_default();
            auto feature=document::PartDocument::create_feature_container(owned.id);
            owned.owner_container_id=feature.id;document.sketches.push_back(owned);
            feature.feature.type=document::FeatureType::Point;
            feature.placement=p;document.history.push_back(feature);
            auto construction=document::PartDocument::create_construction(document::ConstructionKind::Point);
            construction.references=p.references;document.constructions.push_back(construction);
            auto restored=document::PartDocument::from_serialized(document.serialized());
            check(restored.history.front().placement.references==p.references &&
                restored.constructions.front().references==p.references,"Native document lost placement branches");
            planar.offset=10;check(indexed_resolve(p,geometry),"Conic tangency rejected");
            near(rotated?p.z-12:p.y,0);check(curved.solution_branch==branch,"Tangency erased branch");
            p=nlohmann::json(p).get<document::Placement>();
            p.references[reverse?0:1].offset=6;
            check(indexed_resolve(p,geometry),"Conic branch did not leave tangency");
            near(rotated?p.z-12:p.y,side*(ellipse?4:8));
            auto choices=document::placement_solution_branches(p,geometry);
            check(choices.size()==2,"Conic did not offer both branches");
            const auto before=p;p.references[reverse?0:1].offset=11;
            check(!indexed_resolve(p,geometry),"Unreachable conic offset accepted");
            near(p.x,before.x);near(p.y,before.y);near(p.z,before.z);
        }
    }
    auto surface=std::make_shared<kernel::SurfaceGeometry>();surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;surface->radius=50;
    auto x=std::make_shared<kernel::SurfaceGeometry>();x->axis={1,0,0};
    auto z=std::make_shared<kernel::SurfaceGeometry>();z->axis={0,0,1};
    kernel::ViewerReferenceGeometry g;g.triangle_references={{"cylinder","face",{},surface},{"x","face",{},x},{"z","face",{},z}};
    std::array<int,3> order{0,1,2};
    {
        auto geometry=g;geometry.triangle_references[1].owner_id="a:origin";
        document::Placement p;p.x=30;p.y=-40;p.z=7;
        p.references={{{},"cylinder","face",0,true},{{},"a:origin","face",30,true},{{},"z","face",7,true}};
        check(indexed_resolve(p,geometry),"Copy branch fixture failed");
        auto json=nlohmann::json(p);document::remap_document_identity(json,"a","zz");
        p=json.get<document::Placement>();geometry.triangle_references[1].owner_id="zz:origin";
        check(indexed_resolve(p,geometry),"Save As lost branch source identities");
        near(p.x,30);near(p.y,-40);near(p.z,7);
    }
    do {for(int side:{-1,1}) {
        document::Placement p;p.x=30;p.y=40*side;p.z=7;
        const std::vector<document::ConstructionReference> refs={{{},"cylinder","face",0,true},{{},"x","face",30,true},{{},"z","face",7,true}};
        for(int index:order)p.references.push_back(refs[index]);
        check(indexed_resolve(p,g),"Cylinder branch order failed");near(p.y,40*side);
        const auto set_x=[&](double value){for(auto& ref:p.references)if(ref.owner_id=="x")ref.offset=value;};
        set_x(50);check(indexed_resolve(p,g),"Cylinder tangency failed");near(p.y,0);
        p=nlohmann::json(p).get<document::Placement>();set_x(30);
        check(indexed_resolve(p,g),"Cylinder branch lost after tangency/reopen");near(p.y,40*side);
        const auto choices=document::placement_solution_branches(p,g);check(choices.size()==2,"Cylinder branches missing");
        set_x(60);const auto before=p;check(!indexed_resolve(p,g),"Impossible cylinder branch accepted");near(p.x,before.x);near(p.y,before.y);
    }}while(std::next_permutation(order.begin(),order.end()));
}
void history() {
    auto doc=document::PartDocument::create_default();
    auto source=document::PartDocument::create_sketch_container();
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;
    const auto circle=sketch.add_circle(0,0,10);
    auto target=zima::test::rectangular_feature(doc,{100,80,50});
    const auto point=sketch.add_point(10,0);
    target.placement.references={{{},sketch.id,"point:"+point},
        {{},sketch.id,"circle:"+circle,0,false,"direction",true,true}};
    doc.sketches.insert(doc.sketches.begin(),sketch);doc.history={source,target};
    doc.history_order={{document::PartHistoryKind::Feature,source.id},{document::PartHistoryKind::Feature,target.id}};
    doc.resolve_constructions();
    check(doc.history.back().placement.reference_valid,"Earlier Sketch reference was not published");
    near(doc.history.back().placement.x,10);
    doc.history.front().placement.x=27;doc.history.front().placement.absolute_rotation_z=90;
    doc.resolve_constructions();
    check(doc.history.back().placement.reference_valid,"Moved source Sketch did not regenerate its dependent");
    near(doc.history.back().placement.x,27);near(doc.history.back().placement.y,10);
    const auto saved=doc.history.back().placement;
    doc.sketches.front().circles.clear();
    doc.resolve_constructions();
    check(!doc.history.back().placement.reference_valid,"Removed curve reference remained valid");
    near(doc.history.back().placement.x,saved.x);near(doc.history.back().placement.y,saved.y);
}

void owned_sketch_reference_regeneration(const std::filesystem::path& file) {
    for (const auto type : {document::FeatureType::Point, document::FeatureType::Axis}) {
        auto part = document::PartDocument::create_default();
        auto profile = sketcher::Sketch::create_default();
        auto source = document::PartDocument::create_feature_container(profile.id);
        source.feature.type = document::FeatureType::Sketch;
        profile.owner_container_id = source.id;
        const auto segment = profile.add_segment(0, 30, 100, 30);
        auto datum_profile = sketcher::Sketch::create_default();
        auto datum = document::PartDocument::create_feature_container(datum_profile.id);
        datum.feature.type = type;
        datum_profile.owner_container_id = datum.id;
        document::BodyHistoryGraph bodies;
        const auto body = bodies.create_body("Sketch reference");
        bodies.insert({document::PartHistoryKind::Feature, source.id});
        bodies.insert({document::PartHistoryKind::Feature, datum.id});
        datum.placement.references = {
            {{}, profile.id, "segment:" + segment, 0, false},
            {{}, body + ":origin", "origin:plane:yz", 22, true}
        };
        if (type == document::FeatureType::Axis) {
            datum.placement.references.front().orientation_role = "front";
            datum.placement.references.front().orientation_drives_rotation = true;
        }
        part.history = {source, datum};
        part.sketches = {profile, datum_profile};
        part.set_body_history(bodies);
        kernel::OcctKernel kernel;
        auto calculated = workspace::calculate_part_with_resolved_references(kernel, part);
        const auto verify_datum = [&](const auto& model, double y) {
            const auto& resolved = *model.find_container(datum.id);
            check(resolved.placement.reference_valid, "Full calculation lost a native Sketch segment");
            check(resolved.placement.references == datum.placement.references, "Datum reference identity changed");
            near(resolved.placement.x, 22);
            near(resolved.placement.y, y);
            near(resolved.placement.z, 0);
        };
        verify_datum(part, 30);
        part.save(file, calculated);
        part = document::PartDocument::load(file);
        verify_datum(part, 30);
        part.find_container(source.id)->placement.y = 8;
        calculated = workspace::calculate_part_with_resolved_references(kernel, part);
        verify_datum(part, 38);
        part.find_container(source.id)->suppressed = true;
        static_cast<void>(workspace::calculate_part_with_resolved_references(kernel, part));
        const auto& retained = part.find_container(datum.id)->placement;
        check(!retained.reference_valid, "Suppressed Sketch remained usable");
        near(retained.x, 22);
        near(retained.y, 38);
    }
}

void third_direction() {
    auto source=sketcher::Sketch::create_default();
    const auto arc=source.add_arc(0,-10,0,0,-7.66044443118978,-3.572123903134605);
    auto geometry=source.placement_reference_geometry();
    const auto point=source.arcs.front().end_point_id;
    document::Placement two;
    two.references={{{},source.id,"point:"+point},{{},source.id,"arc:"+arc,0,false,"direction",true,true}};
    check(indexed_resolve(two,geometry),"Third-reference baseline failed");
    const auto n=front(two);const kernel::Vec3 anchor{two.x,two.y,two.z};
    // An orientation-only straight reference supplies its direction, wherever
    // it lies. Its offset and length must not relocate the existing anchor.
    for(bool exact:{false,true})for(bool reverse:{false,true})for(double offset:{0.,100.}) {
        kernel::ViewerEdge line;line.reference={"remote","line",{}};
        line.points={{anchor.x+offset,anchor.y+50,anchor.z+20},{anchor.x+offset,anchor.y+50,anchor.z+30}};
        if(reverse)std::ranges::reverse(line.points);
        if(exact)line.exact_spline=kernel::BSplineGeometry{1,line.points,{0,0,1,1},{1,1}};
        auto g=geometry;g.edges.push_back(line);
        auto placed=two;placed.references.push_back({{},"remote","line",0,false,"direction",true,true});
        check(document::orientation_constraint_remaining_dof(placed.references,g,true,anchor)==0,"Third remote straight reference did not close roll DOF");
        check(indexed_resolve(placed,g),"Third remote straight reference failed");
        near(placed.x,anchor.x);near(placed.y,anchor.y);near(placed.z,anchor.z);
        near(front(placed).x,n.x);near(front(placed).y,n.y);near(front(placed).z,n.z);
        near(top(placed).x,0);near(top(placed).y,0);near(top(placed).z,reverse?-1:1);
        const auto saved=placed;
        for(int i=0;i<10;++i){check(indexed_resolve(placed,g),"Third-reference repeated solve failed");near(placed.rotation_x,saved.rotation_x);near(placed.rotation_y,saved.rotation_y);near(placed.rotation_z,saved.rotation_z);}
        // Constructions and ordinary feature containers share this contract.
        auto datum=document::PartDocument::create_construction(document::ConstructionKind::Plane);
        datum.references=placed.references;
        check(document::resolve_construction(datum,g),"Construction third remote direction failed");
        near(datum.origin.x,anchor.x);near(datum.origin.y,anchor.y);near(datum.origin.z,anchor.z);
    }
    for(int invalid:{0,1,2}) {
        auto g=geometry;kernel::ViewerEdge line;line.reference={"bad","line",{}};
        const kernel::Vec3 remote{anchor.x+100,anchor.y+100,anchor.z+100};
        line.points={remote,{remote.x+n.x*10,remote.y+n.y*10,remote.z+n.z*10}};
        if(invalid==1)line.points.back()=remote; // No direction.
        if(invalid==2)line.points.insert(line.points.begin()+1,{remote.x+10,remote.y-10,remote.z+10}); // Remote bend, no tangent at anchor.
        line.exact_spline=kernel::BSplineGeometry{1,line.points,invalid==2?std::vector<double>{0,0,.5,1,1}:std::vector<double>{0,0,1,1},std::vector<double>(line.points.size(),1)};
        g.edges.push_back(line);auto placed=two;placed.references.push_back({{},"bad","line",0,false,"direction",true,true});
        if (invalid == 0) {
            check(indexed_resolve(placed,g),"A redundant parallel direction invalidated the anchor");
            check(document::orientation_constraint_remaining_dof(placed.references,g,true,anchor)==1,
                "A parallel direction consumed roll");
        } else check(!indexed_resolve(placed,g),"Invalid third direction accepted");
        near(placed.x,two.x);near(placed.y,two.y);near(placed.z,two.z);
        near(placed.rotation_x,two.rotation_x);near(placed.rotation_y,two.rotation_y);near(placed.rotation_z,two.rotation_z);
    }
}
void ordered_frames() {
    auto doc = document::PartDocument::create_default();
    auto source = document::PartDocument::create_sketch_container();
    auto sketch = sketcher::Sketch::create_default(); sketch.owner_container_id = source.id;
    const auto segment = sketch.add_segment(-10,0,10,0);
    const auto anchor = sketch.add_point(10,0);
    auto g = doc.origin_viewer_mesh().original_references;
    const auto sg = sketch.placement_reference_geometry();
    g.edges.insert(g.edges.end(),sg.edges.begin(),sg.edges.end());
    g.points.insert(g.points.end(),sg.points.begin(),sg.points.end());
    auto remote=sketcher::Sketch::create_default();const auto remote_id=remote.add_segment(20,20,20,40);
    for(const auto origin:std::vector<kernel::Vec3>{{0,0,0},{0,25,0},{20,30,0},{30,50,0}}) {
        document::Placement placed;placed.x=origin.x;placed.y=origin.y;placed.z=origin.z;
        placed.references={{{},remote.id,"segment:"+remote_id,0,false,"front",true}};
        check(indexed_resolve(placed,remote.placement_reference_geometry()),"Remote trimmed segment rejected initial attachment");
        near(placed.x,20);near(placed.y,std::clamp(origin.y,20.,40.));near(placed.z,0);
    }
    const document::ConstructionReference edge{{},sketch.id,"segment:"+segment,0,false,"front",true};
    const document::ConstructionReference face{{},doc.document_id+":origin","origin:plane:xy",0,true,"top",true};
    const document::ConstructionReference point{{},sketch.id,"point:"+anchor};
    const auto verify_frame = [&](const document::Placement& placed, kernel::Vec3 expected_front) {
        check(placed.reference_valid,"Ordered placement failed");
        near(placed.x,10);near(placed.y,0);near(placed.z,0);
        near(front(placed).x,expected_front.x);near(front(placed).y,expected_front.y);near(front(placed).z,expected_front.z);
        check(document::orientation_constraint_remaining_dof(placed.references,g,true,{10,0,0})==0,
            "Edge, incident plane and endpoint must have zero rotations");
    };
    for (bool plane_first : {false,true}) {
        document::Placement p;
        p.references = plane_first ? std::vector{face,edge,point} : std::vector{edge,face,point};
        const auto authored=p.references;
        document::normalize_container_front_references(p.references);
        check(p.references==authored,"Normalization reinterpreted explicit FRONT/TOP roles");
        check(indexed_resolve(p,g),"FRONT/TOP sequence rejected");
        // The roles are explicitly authored, independently of input order.
        const kernel::Vec3 n{1,0,0};
        verify_frame(p,n);
        // Edge/plane/point defines the container's local XY work plane for an
        // owned Sketch, independently of the authored reference order.
        check(document::automatic_sketch_work_plane(p.references,g)==
            sketcher::SketchPlane::XY,
            "Edge/plane/point did not select local XY");
        for (bool automatic : {false,true}) {
            auto model=doc;auto target=document::PartDocument::create_sketch_container();target.placement=p;
            auto owned=sketcher::Sketch::create_default();owned.owner_container_id=target.id;
            owned.plane_auto=automatic;owned.plane=sketcher::SketchPlane::XY;owned.plane_offset=3;
            model.history={source,target};model.sketches={sketch,owned};
            model.history_order={{document::PartHistoryKind::Feature,source.id},{document::PartHistoryKind::Feature,target.id}};
            model.resolve_constructions();verify_frame(model.history.back().placement,n);
            const auto& resolved=model.sketches.back();
            const auto expected=top(model.history.back().placement);
            near(resolved.resolved_normal.x,expected.x);near(resolved.resolved_normal.y,expected.y);near(resolved.resolved_normal.z,expected.z);
            near(resolved.resolved_origin.x,10+3*expected.x);near(resolved.resolved_origin.y,3*expected.y);near(resolved.resolved_origin.z,3*expected.z);
        }
    }
    // Verify both sides of the 0.01 degree threshold, including antiparallel
    // directions, flips, retained free roll, and a usable third direction.
    for (double degrees : {0.,0.001,0.009,0.011,0.1,90.,179.989,179.991,180.}) {
        const double angle=degrees*std::numbers::pi/180;
        auto geometry=g;
        geometry.axes.push_back({{0,0,0},{std::cos(angle),std::sin(angle),0},100,{"test","second",{}}});
        geometry.axes.push_back({{0,0,0},{0,0,1},100,{"test","third",{}}});
        auto p=document::Placement{};p.absolute_rotation_y=37;
        p.references={edge,{{},"test","second",0,false,"top",true,true}};
        const bool independent=degrees>=0.01 && degrees<=179.99;
        check(indexed_resolve(p,geometry),"Near-parallel reference rejected placement");
        near(front(p).x,1);near(front(p).y,0);near(front(p).z,0);
        check(document::orientation_constraint_remaining_dof(p.references,geometry,true)==(independent?0:1),
            "Frame and DOF disagree at angular limit");
        if(!independent)near(p.absolute_rotation_y,37);
        for(int i=0;i<20;++i){const auto before=p;check(indexed_resolve(p,geometry),"Repeated frame failed");near(p.rotation_x,before.rotation_x);near(p.rotation_y,before.rotation_y);near(p.rotation_z,before.rotation_z);}
        p.references.push_back({{},"test","third",0,false,"top",true,true});
        check(indexed_resolve(p,geometry)&&document::orientation_constraint_remaining_dof(p.references,geometry,true)==0,
            "Parallel second direction prevented a useful third direction");
    }
}
void verify() {
    auto sketch=sketcher::Sketch::create_default();
    const auto circle=sketch.add_circle(0,0,10);
    const auto geometry=sketch.placement_reference_geometry();
    const auto curve=*geometry.edges.front().exact_spline;
    for(double t:{0.,.1,.25,.48,.75,1.}) {
        const auto p=kernel::bspline_value(curve,t),d=kernel::bspline_derivative(curve,t);
        near(std::hypot(p.x,p.y),10);near(p.x*d.x+p.y*d.y,0);
        check(length(d)>1,"Exact circular tangent disappeared");
        const auto q=kernel::project_bspline(curve,p,t);
        near(q.squared_distance,0,1e-16);
    }
    for(const auto initial:std::vector<kernel::Vec3>{{14,0,3},{-8,9,-2},{0,-6,0},{0,0,0}}) {
        document::Placement p;p.x=initial.x;p.y=initial.y;p.z=initial.z;
        p.references={{{},sketch.id,"circle:"+circle,0,false,"front",true}};
        check(indexed_resolve(p,geometry),"Circle placement failed");
        near(std::hypot(p.x,p.y),10);near(p.z,0);
        const auto before=p;check(indexed_resolve(p,geometry),"Repeated circle placement failed");
        near(p.x,before.x);near(p.y,before.y);
    }
    kernel::Vec3 p{10,0,0};
    check(kernel::solve_curve_constraints({curve},{{{1,0,0},0}},p),"Circle/diametral-plane intersection failed");
    near(p.x,0);near(std::abs(p.y),10);near(p.z,0);
    const auto before=p;
    check(!kernel::solve_curve_constraints({curve},{{{1,0,0},20}},p),"Impossible circle/plane accepted");
    near(p.x,before.x);near(p.y,before.y);
    auto support=geometry;support.points.push_back({{10,0,0},{"anchor","point",{}}});
    document::Placement attached;
    attached.references={{{},"anchor","point"},{{},sketch.id,"circle:"+circle,0,false,"direction",true,true}};
    check(indexed_resolve(attached,support),"Point plus circular tangent failed");
    near(attached.x,10);near(attached.y,0);near(attached.rotation_x,0);near(attached.rotation_z,0);
    support.points.back().position={11,0,0};const auto saved=attached;
    check(!indexed_resolve(attached,support),"Off-curve anchor accepted for tangent placement");
    near(attached.x,saved.x);near(attached.rotation_z,saved.rotation_z);
}
void boundaries() {
    {
        kernel::BSplineGeometry line{1,{{70.14490047893533,-49.51340343634951,155.30243499497485},
            {170.1234,-49.226,136.44}},{0,0,1,1},{1,1}};
        auto point=kernel::bspline_value(line,.37);
        const std::vector<std::pair<kernel::Vec3,double>> planes{{{1,0,0},point.x}};
        const auto exact=point;
        for(int i=0;i<20;++i) {
            check(kernel::solve_curve_constraints({line},planes,point),"Oblique attachment failed");
            check(point==exact,"Satisfied trimmed edge drifted on repeated solve");
        }
        for(auto& pole:line.poles)pole.z+=.1;
        check(kernel::solve_curve_constraints({line},planes,point),"Changed source edge failed");
        near(point.z,exact.z+.1,1e-7);
    }
    auto sketch=sketcher::Sketch::create_default();const auto id=sketch.add_segment(5,0,15,0);
    auto g=sketch.placement_reference_geometry();
    document::Placement p;p.x=10;p.references={{{},sketch.id,"segment:"+id}};
    check(indexed_resolve(p,g),"Finite segment attachment failed");near(p.x,10);
    g.points.push_back({{20,0,0},{"anchor","point",{}}});
    p.references.push_back({{},"anchor","point"});
    check(!indexed_resolve(p,g),"Trimmed segment extended past its endpoint");near(p.x,10);
    g.axes.push_back({{5,0,0},{1,0,0},10,{"axis","axis",{}}});p.references.front()={{},"axis","axis"};
    check(indexed_resolve(p,g),"Explicit infinite Axis lost its meaning");near(p.x,20);
    auto circle=sketcher::Sketch::create_default();const auto cid=circle.add_circle(0,0,10);
    g=circle.placement_reference_geometry();p={};p.x=10;p.references={{{},circle.id,"circle:"+cid,0,false,"front",true}};
    check(indexed_resolve(p,g),"Circular initial position failed");
    check(workspace::assign_placement_dimension(p,g,"y",6),"Free curve coordinate is not editable");
    check(indexed_resolve(p,g),"Circular coordinate edit failed");near(p.x,8);near(p.y,6);
    check(!workspace::assign_placement_dimension(p,g,"z",2),"Constrained coordinate became editable");
    const auto before=p;
    check(!workspace::assign_placement_dimension(p,g,"y",21) && p==before,"Out-of-range coordinate changed the curve attachment");
    check(workspace::assign_placement_dimension(p,g,"rotation_y",35),"Remaining rotation became uneditable");
    check(indexed_resolve(p,g),"Free rotation invalidated circular placement");
    near(p.y,6);near(std::hypot(p.x,p.y),10);
    // Reject ambiguous tangents at a polyline corner and a self crossing.
    for(const auto& curve:std::vector<kernel::BSplineGeometry>{
        {1,{{-10,0,0},{0,0,0},{0,10,0}},{0,0,.5,1,1},{1,1,1}},
        {1,{{-10,-10,0},{10,10,0},{-10,10,0},{10,-10,0}},{0,0,.33,.66,1,1},{1,1,1,1}}}) {
        g={};kernel::ViewerEdge edge;edge.reference={"curve","edge",{}};edge.points=curve.poles;edge.exact_spline=curve;g.edges.push_back(edge);
        g.points.push_back({{0,0,0},{"anchor","point",{}}});
        p={};p.x=42;p.references={{{},"anchor","point"},{{},"curve","edge",0,false,"direction",true,true}};
        check(!indexed_resolve(p,g),"Ambiguous curve tangent accepted");near(p.x,42);
    }
}
void native_transactions(const std::filesystem::path& file) {
    auto doc=document::PartDocument::create_default();const auto document_id=doc.document_id;
    auto source=document::PartDocument::create_sketch_container();
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;
    const auto circle=sketch.add_circle(0,0,10),point=sketch.add_point(10,0);
    doc.sketches={sketch};doc.history={source};doc.history_order={{document::PartHistoryKind::Feature,source.id}};
    doc.resolve_constructions();
    workspace::Workspace live;live.add_part(doc,{},file);live.activate(document_id);kernel::OcctKernel kernel;
    auto fixture=doc;auto box=zima::test::rectangular_feature(fixture);const auto target=box.id;
    workspace::commit_profile(live,kernel,document_id,box,workspace::ProfileEditMode::Create,fixture.sketches.back());
    auto working_directory=file.parent_path();command_host::Host host(live,kernel,working_directory);
    const auto run=[&](const char* name,commands::Json args=commands::Json::object()) {
        auto result=host.execute({{"command",name},{"arguments",args}});
        if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);
        return result.data;
    };
    const auto request=[&](int index,const std::string& key){return commands::Json{{"object",target},{"index",index},{"reference",{{"owner",sketch.id},{"key",key}}}};};
    const auto current=[&] {return *live.open_part(document_id)->session.document().find_container(target);};
    run("placement.reference.set",request(0,"point:"+point));
    const auto anchor=current();near(anchor.placement.x,10);
    run("placement.reference.set",request(1,"circle:"+circle));
    const auto tangent=current();near(front(tangent.placement).y,1);
    run("undo");check(current()==anchor,"Tangent assignment is not one Undo step");
    run("redo");check(current()==tangent,"Tangent Redo changed its native identity");
    const auto revision=live.open_part(document_id)->session.revision();
    const auto rejected=host.execute({{"command","placement.reference.set"},{"arguments",request(0,"point:missing")}});
    check(!rejected.ok && current()==tangent && revision==live.open_part(document_id)->session.revision(),"Invalid curve assignment changed committed state");
    run("save");std::vector<kernel::BodyResult> cached;
    auto loaded=document::PartDocument::load(file,&cached);
    check(*loaded.find_container(target)==tangent && !cached.empty(),"Native roundtrip lost dependent frame or cache");
    loaded.resolve_constructions(cached.back().mesh.original_references);
    near(loaded.find_container(target)->placement.x,10);near(front(loaded.find_container(target)->placement).y,1);
    // Query and assignment use the persisted native Sketch, with no new kernel evaluation.
    const auto geometry=loaded.sketch_placement_reference_geometry(target);
    check(geometry.edges.size()==1,"Saved native source curve was not queryable");
    const auto reference=geometry.edges.front().reference;
    kernel::ViewerReferenceGeometry occurrences;
    workspace::ReferenceFrame frame;frame.instance_prefix="first/";
    workspace::append_original_reference_geometry(occurrences,geometry,frame,[](auto,const auto&,const auto&,const auto&){return true;});
    frame.instance_prefix="second/";
    workspace::append_original_reference_geometry(occurrences,geometry,frame,[](auto,const auto&,const auto&,const auto&){return true;});
    check(occurrences.edges.size()==2 && occurrences.edges[0].reference.instance_path!=occurrences.edges[1].reference.instance_path &&
        occurrences.edges[0].reference.owner_id==reference.owner_id,"Repeated occurrence identity collapsed");
}
void solid_edges(const std::filesystem::path& file) {
    auto doc=document::PartDocument::create_default();auto cylinder=zima::test::circular_feature(doc,40,50);
    cylinder.placement.x=31;cylinder.placement.y=-17;cylinder.placement.z=5;
    cylinder.placement.absolute_rotation_x=35;cylinder.placement.rotation_x=35;
    doc.history.push_back(cylinder);doc.resolve_constructions();
    kernel::OcctKernel kernel;auto result=kernel.evaluate_history(doc.kernel_operations());
    const auto& geometry=result.back().mesh.original_references;unsigned curved=0;
    for(const auto& edge:geometry.edges) {
        check(edge.exact_spline.has_value(),"Calculated original edge has no exact persisted curve");
        for(const auto& sample:edge.points)near(kernel::project_bspline(*edge.exact_spline,sample).squared_distance,0,1e-10);
        if(edge.exact_spline->degree<2)continue;++curved;
        for(double t:{0.,.17,.5,.83,1.}) {
            const auto point=kernel::bspline_value(*edge.exact_spline,t);auto references=geometry;
            references.points.push_back({point,{"anchor","point",{}}});
            document::Placement p;p.references={{{},"anchor","point"},{{},edge.reference.owner_id,edge.reference.semantic_key,0,false,"direction",true,true}};
            check(indexed_resolve(p,references),"Located solid circular edge failed tangent placement");
            near(p.x,point.x);near(p.y,point.y);near(p.z,point.z);
        }
    }
    check(curved>=2,"Cylinder fixture omitted circular edges");
    doc.save(file,result);std::vector<kernel::BodyResult> reopened;static_cast<void>(document::PartDocument::load(file,&reopened));
    check(reopened.back().mesh.original_references.edges.front().exact_spline==geometry.edges.front().exact_spline,"Exact edge packet did not survive native save/reopen");
}
void third_direction_transactions(const std::filesystem::path& file) {
    for(bool transformed:{false,true}) {
        auto doc=document::PartDocument::create_default();
        auto box=zima::test::rectangular_feature(doc,{100,80,50});box.placement.x=100;
        if(transformed){box.placement.absolute_rotation_x=23;box.placement.absolute_rotation_z=41;}
        auto source=document::PartDocument::create_sketch_container();
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;
        const auto arc=sketch.add_arc(0,-10,0,0,-7.66044443118978,-3.572123903134605);
        const auto line=sketch.add_segment(25,30,40,30);
        if(transformed){source.placement.x=17;source.placement.absolute_rotation_x=32;source.placement.absolute_rotation_z=-19;}
        doc.history={box,source};doc.sketches.push_back(sketch);
        doc.history_order={{document::PartHistoryKind::Feature,box.id},{document::PartHistoryKind::Feature,source.id}};
        doc.resolve_constructions();kernel::OcctKernel kernel;
        const auto cache=kernel.evaluate_history(doc.kernel_operations());
        check(!cache.empty(),"Third-direction box calculation missing");
        workspace::Workspace live;const auto id=doc.document_id;live.add_part(doc,cache);live.activate(id);
        auto target=document::PartDocument::create_sketch_container();auto pending=sketcher::Sketch::create_default();pending.owner_container_id=target.id;
        document::Placement placement;placement.references={{{},sketch.id,"point:"+sketch.arcs.front().end_point_id},{{},sketch.id,"arc:"+arc,0,false,"direction",true,true}};
        check(workspace::commit_part_sketch_properties(live,kernel,id,pending,placement,target),"Third-direction Sketch creation failed");
        const auto baseline=live.open_part(id)->session.document().find_container(target.id)->placement;
        const auto expected_front=front(baseline);
        auto directory=file.parent_path();command_host::Host host(live,kernel,directory);
        const auto run=[&](const char* name,commands::Json args=commands::Json::object()) {
            const auto result=host.execute({{"command",name},{"arguments",args}});
            if(!result.ok)throw std::runtime_error(std::string("Third direction ")+name+": "+result.message);
        };
        std::vector<kernel::EdgeReference> references{{sketch.id,"segment:"+line,{}}};
        for(const auto& edge:cache.back().mesh.original_references.edges)references.push_back(edge.reference);
        const auto verify=[&](const document::PartDocument& current) {
            const auto& p=current.find_container(target.id)->placement;
            check(p.reference_valid,"Third-direction native Sketch became invalid");
            near(p.x,baseline.x);near(p.y,baseline.y);near(p.z,baseline.z);
            near(front(p).x,expected_front.x);near(front(p).y,expected_front.y);near(front(p).z,expected_front.z);
            const auto s=std::ranges::find(current.sketches,pending.id,&sketcher::Sketch::id);
            near(std::abs(s->resolved_normal.x*expected_front.x+s->resolved_normal.y*expected_front.y+s->resolved_normal.z*expected_front.z),1);
        };
        for(const auto& reference:references) {
            run("placement.reference.set",{{"object",target.id},{"index",2},{"reference",{{"owner",reference.owner_id},{"key",reference.semantic_key}}}});
            verify(live.open_part(id)->session.document());
            run("undo");verify(live.open_part(id)->session.document());run("redo");verify(live.open_part(id)->session.document());
            const auto& current=live.open_part(id)->session.document();current.save(file,cache);
            std::vector<kernel::BodyResult> reopened;auto loaded=document::PartDocument::load(file,&reopened);
            loaded.resolve_constructions(reopened.back().mesh.original_references);verify(loaded);
        }
        check(references.size()>=13,"Box fixture omitted original edges");
    }
}
void body_history() {
    kernel::OcctKernel kernel;workspace::Workspace live;command_host::Options options;
    const auto templates=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/templates";
    options.settings=[templates]{return command_host::Settings{{templates,"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    auto directory=std::filesystem::temp_directory_path();command_host::Host host(live,kernel,directory,options);
    const auto run=[&](const char* name,commands::Json args=commands::Json::object()) {
        const auto result=host.execute({{"command",name},{"arguments",args}});
        if(!result.ok)throw std::runtime_error(std::string("Cross-Body ")+name+": "+result.code+": "+result.message);
        return result.data;
    };
    run("new",{{"type","part"},{"name","Curve references across Bodies"}});
    const auto id=live.active_document_id();const auto first=live.open_part(id)->session.document().body_history.active_body_id();
    const auto sketch=run("sketch.create",{{"name","Source curve"}}).at("sketch").get<std::string>();
    const auto circle=run("sketch.circle.create",{{"sketch",sketch},{"center",{0,0}},{"radius_mm",10}}).at("geometry").get<std::string>();
    const auto point=run("sketch.point.create",{{"sketch",sketch},{"position",{10,0}}}).at("point").get<std::string>();
    run("placement.set",{{"object",first},{"values",{{"reference_offset:0",11}}}});
    const auto second=run("body.create",{{"name","Dependent body"}}).at("body").get<std::string>();
    run("placement.set",{{"object",second},{"values",{{"reference_offset:0",30}}}});
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(n,std::move(a));},{{"length_mm","1"},{"width_mm","1"},{"height_mm","1"}}).at("container").get<std::string>();
    const auto request=[&](const std::string& object,int index,const std::string& key) {
        return commands::Json{{"object",object},{"index",index},{"reference",{{"owner",sketch},{"key",key}}}};
    };
    run("placement.reference.set",request(box,0,"point:"+point));
    run("placement.reference.set",request(box,1,"circle:"+circle));
    const auto position=[&] {
        const auto& doc=live.open_part(id)->session.document();const auto p=doc.find_container(box)->placement;
        const auto origin=doc.body_history.find(second)->scope.translation();return kernel::Vec3{p.x+origin.x,p.y+origin.y,p.z+origin.z};
    };
    near(position().x,10);near(position().z,11);
    run("placement.set",{{"object",first},{"values",{{"reference_offset:0",17}}}});
    near(position().x,10);near(position().z,17);
    // The body frame itself can consume an earlier body's native Sketch.
    // Its initial X/Y datum planes would conflict with that point. A point
    // must not silently discard the user's other existing position rows.
    const auto before_body=*live.open_part(id)->session.document().body_history.find(second);
    const auto conflict=host.execute({{"command","placement.reference.set"},{"arguments",request(second,0,"point:"+point)}});
    check(!conflict.ok && *live.open_part(id)->session.document().body_history.find(second)==before_body,
        "Contradictory Body datum planes were silently discarded");
    run("placement.reference.remove",{{"object",second},{"index",2}});
    run("placement.reference.remove",{{"object",second},{"index",1}});
    run("placement.reference.set",request(second,0,"point:"+point));
    near(position().x,10);near(position().z,17);
    const auto later_sketch=run("sketch.create",{{"name","Later source"}}).at("sketch").get<std::string>();
    const auto later_point=run("sketch.point.create",{{"sketch",later_sketch},{"position",{10,0}}}).at("point").get<std::string>();
    const auto revision=live.open_part(id)->session.revision();
    const auto rejected=host.execute({{"command","placement.reference.set"},{"arguments",{
        {"object",box},{"index",0},{"reference",{{"owner",later_sketch},{"key","point:"+later_point}}}}}});
    check(!rejected.ok && rejected.code=="reference_not_available" && revision==live.open_part(id)->session.revision(),
        "A later native Sketch introduced a history cycle");
}
void saved_endpoint_study(const std::filesystem::path& file) {
    std::vector<kernel::BodyResult> cache;
    auto doc=document::PartDocument::load(file,&cache);
    check(doc.sketches.size()>=2,"Endpoint study needs two Sketches");
    const auto source=doc.sketches[doc.sketches.size()-2],target=doc.sketches.back();
    check(!source.arcs.empty(),"Endpoint study needs an arc");
    workspace::Workspace live;kernel::OcctKernel kernel;
    const auto id=doc.document_id;
    live.add_part(doc,cache);live.activate(id);
    const auto& arc=source.arcs.front();
    static_cast<void>(workspace::set_part_sketch_reference(live,kernel,id,target.id,0,{{},source.id,"point:"+arc.end_point_id}));
    static_cast<void>(workspace::set_part_sketch_reference(live,kernel,id,target.id,1,{{},source.id,"arc:"+arc.id}));
    const auto& result=live.open_part(id)->session.document();
    const auto placed=std::ranges::find(result.sketches,target.id,&sketcher::Sketch::id);
    const auto curves=result.sketch_placement_reference_geometry(target.owner_container_id);
    const auto edge=std::ranges::find_if(curves.edges,[&](const auto& e){return e.reference.owner_id==source.id&&e.reference.semantic_key=="arc:"+arc.id;});
    check(edge!=curves.edges.end()&&edge->exact_spline.has_value(),"Source arc unavailable");
    const auto tangent=kernel::bspline_derivative(*edge->exact_spline,1);
    const auto n=placed->resolved_normal;
    const double alignment=std::abs((n.x*tangent.x+n.y*tangent.y+n.z*tangent.z)/length(tangent));
    std::cout<<"Saved endpoint study normal/tangent alignment: "<<alignment<<'\n';
    near(alignment,1);
}
void sketch_endpoint_assignments(const std::filesystem::path& file) {
    for(int kind=0;kind<3;++kind)for(bool transformed:{false,true})for(bool end:{false,true}) {
        auto doc=document::PartDocument::create_default();
        auto source=document::PartDocument::create_sketch_container();
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;
        std::string curve,point;
        if(kind==0) {
            curve="segment:"+sketch.add_segment(-7,2,13,9);
            point=end?sketch.segments.front().second_point_id:sketch.segments.front().first_point_id;
        } else if(kind==1) {
            curve="arc:"+sketch.add_arc(0,-10,0,0,-7.66044443118978,-3.572123903134605);
            point=end?sketch.arcs.front().end_point_id:sketch.arcs.front().start_point_id;
        } else {
            curve="bspline:"+sketch.add_bspline({{0,0},{3,9},{12,-7},{17,2}});
            point=end?sketch.bsplines.front().control_point_ids.back():sketch.bsplines.front().control_point_ids.front();
        }
        if(transformed) {
            source.placement.x=50;source.placement.y=40;source.placement.z=.5;
            source.placement.absolute_rotation_z=-90;
            sketch.plane=sketcher::SketchPlane::XZ;sketch.plane_auto=false;
        }
        doc.history={source};doc.sketches={sketch};doc.history_order={{document::PartHistoryKind::Feature,source.id}};
        doc.resolve_constructions();
        auto target=document::PartDocument::create_sketch_container();
        auto pending=sketcher::Sketch::create_default();pending.owner_container_id=target.id;
        static_cast<void>(pending.add_segment(0,0,20,0));
        // Creation uses the dialog's pending rows, then editing uses the same
        // shared native reference commands as an existing Sketch container.
        document::Placement placement;
        placement.references={{{},sketch.id,"point:"+point},{{},sketch.id,curve,0,false,"direction",true,true}};
        workspace::Workspace live;kernel::OcctKernel kernel;const auto id=doc.document_id;
        live.add_part(doc);live.activate(id);
        check(workspace::commit_part_sketch_properties(live,kernel,id,pending,placement,target),"Endpoint Sketch creation failed");
        const auto verify=[&](const document::PartDocument& current) {
            const auto& p=current.find_container(target.id)->placement;
            check(p.reference_valid,"Endpoint Sketch placement invalid");
            const auto geometry=current.sketch_placement_reference_geometry(target.id);
            const auto e=std::ranges::find_if(geometry.edges,[&](const auto& e){return e.reference.owner_id==sketch.id&&e.reference.semantic_key==curve;});
            check(e!=geometry.edges.end()&&e->exact_spline.has_value(),"Endpoint source curve missing");
            const auto q=kernel::bspline_value(*e->exact_spline,end?1:0),d=kernel::bspline_derivative(*e->exact_spline,end?1:0);
            const auto s=std::ranges::find(current.sketches,pending.id,&sketcher::Sketch::id);
            near(p.x,q.x);near(p.y,q.y);near(p.z,q.z);
            near(std::abs((s->resolved_normal.x*d.x+s->resolved_normal.y*d.y+s->resolved_normal.z*d.z)/length(d)),1);
            check(s->plane_auto&&s->plane==sketcher::SketchPlane::XZ,"Saved automatic plane is not perpendicular to tangent");
            check(document::orientation_constraint_remaining_dof(p.references,geometry,true,q)==1,"Endpoint tangent lost free roll");
        };
        verify(live.open_part(id)->session.document());
        auto directory=file.parent_path();command_host::Host host(live,kernel,directory);
        const auto run=[&](const char* name,commands::Json args=commands::Json::object()) {
            const auto result=host.execute({{"command",name},{"arguments",args}});
            if(!result.ok)throw std::runtime_error(std::string("Endpoint Sketch ")+name+": "+result.message);
        };
        run("placement.reference.remove",{{"object",target.id},{"index",1}});
        run("placement.reference.set",{{"object",target.id},{"index",1},{"reference",{{"owner",sketch.id},{"key",curve}}}});
        verify(live.open_part(id)->session.document());
        run("undo");run("redo");verify(live.open_part(id)->session.document());
        run("placement.set",{{"object",target.id},{"values",{{"rotation_y",37}}}});
        verify(live.open_part(id)->session.document());
        auto result=live.open_part(id)->session.document();
        result.history.front().placement.x+=19;result.history.front().placement.absolute_rotation_x=31;
        result.resolve_constructions();verify(result);
        result.save(file);auto loaded=document::PartDocument::load(file);loaded.resolve_constructions();verify(loaded);
    }
}
}
int main(int argc,char** argv){try{
    if(const auto* path=std::getenv("ZIMA_VERIFY_INVALID_PLACEMENT_SOURCE")) {
        std::vector<kernel::BodyResult> cache;
        auto part=document::PartDocument::load(path,&cache);
        const auto found=std::ranges::find(part.history,std::string("Bod 001"),&document::HistoryContainer::name);
        check(found!=part.history.end(),"Requested saved point was not found");
        auto draft=*found;
        auto geometry=part.construction_reference_geometry_for(draft.id,workspace::construction_reference_source_geometry(cache));
        auto resolved=draft.placement;
        check(!indexed_resolve(resolved,geometry),"Saved contradictory point unexpectedly resolved");
        const auto measured=document::measure_placement_reference_offset(draft.placement.references[1],geometry,
            {draft.placement.x,draft.placement.y,draft.placement.z});
        check(measured.has_value(),"Saved plane distance cannot be measured");
        std::cout<<"Saved point: requested plane offset "<<draft.placement.references[1].offset<<", actual "<<*measured<<"\n";
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);live.activate(id);kernel::OcctKernel kernel;
        const auto before=live.open_part(id)->session.document().serialized();const auto revision=live.open_part(id)->session.revision();
        const double authored=draft.placement.references[1].offset;
        draft.name+=" validation";
        workspace::commit_profile(live,kernel,id,draft,workspace::ProfileEditMode::Replace);
        auto& session=live.open_part(id)->session;
        check(session.document().find_container(draft.id)->placement.reference_valid,"Saved circle Point stayed invalid");
        near(session.document().find_container(draft.id)->placement.references[1].offset,authored);
        const auto committed=session.document().serialized();
        check(session.undo() && session.document().serialized()==before,"Circle Point Undo lost authored values");
        check(session.redo() && session.document().serialized()==committed,"Circle Point Redo changed values");
        const auto copy=std::filesystem::temp_directory_path()/("zima-derived-circle-"+draft.id+".prtz");
        session.document().save(copy,session.calculated_boundaries());
        auto reopened=document::PartDocument::load(copy);
        near(reopened.find_container(draft.id)->placement.references[1].offset,authored);
        check(reopened.find_container(draft.id)->placement.reference_valid,"Reopened Point invalid");
        std::filesystem::remove(copy);
        std::cout<<"Saved Point derived distance, authored offset, Undo/Redo and native reopen passed\n";return 0;
    }
    if(argc>1){saved_endpoint_study(argv[1]);return 0;}
    point_circle_parallel_plane();surface_placement();solution_branches();verify();curve_matrix();history();boundaries();third_direction();ordered_frames();
    const auto root=std::filesystem::temp_directory_path();
    const auto prefix="zima-curve-"+document::PartDocument::create_default().document_id;
    const auto native=root/(prefix+".prtz"),solid=root/(prefix+"-solid.prtz");
    native_transactions(native);solid_edges(solid);third_direction_transactions(solid);body_history();sketch_endpoint_assignments(native);
    owned_sketch_reference_regeneration(native);
    std::filesystem::remove(native);std::filesystem::remove(solid);
    std::cout<<"Exact curve placement, tangents, history, native transactions and solid edge checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
