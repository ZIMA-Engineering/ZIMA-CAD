#include <zima/document/part_document.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/placement_drag.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <chrono>
#include <iostream>
#include <numbers>
#include <source_location>
using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-7,const std::source_location where=std::source_location::current()) {
    if(!std::isfinite(a)||std::abs(a-b)>tolerance)throw std::runtime_error("Distance equation line "+std::to_string(where.line())+
        ": expected "+std::to_string(b)+", got "+std::to_string(a));
}
kernel::Vec3 rotate(kernel::Vec3 p,double degrees) {
    const double a=degrees*std::numbers::pi/180.,b=a*.37;
    const kernel::Vec3 q{p.x,p.y*std::cos(b)-p.z*std::sin(b),p.y*std::sin(b)+p.z*std::cos(b)};
    return {q.x*std::cos(a)-q.y*std::sin(a),q.x*std::sin(a)+q.y*std::cos(a),q.z};
}
document::ConstructionReference plane(kernel::ViewerReferenceGeometry& g,const char* id,kernel::Vec3 normal,kernel::Vec3 origin={}) {
    auto support=std::make_shared<kernel::SurfaceGeometry>();support->axis=normal;support->origin=origin;
    support->radial=std::abs(normal.x)<.8?kernel::Vec3{1,0,0}:kernel::Vec3{0,1,0};
    g.vertices={{0,0,0},{1,0,0},{0,1,0}};g.triangles.insert(g.triangles.end(),{0,1,2});
    g.triangle_references.push_back({id,"face","occurrence",support});
    return {"occurrence",id,"face",0,true};
}
document::ConstructionReference line(kernel::ViewerReferenceGeometry& g,const char* id,kernel::Vec3 a,kernel::Vec3 b,bool axis=false) {
    if(axis)g.axes.push_back({a,{b.x-a.x,b.y-a.y,b.z-a.z},100,{id,"axis","occurrence"}});
    else {
        kernel::ViewerEdge edge;edge.reference={id,"edge","occurrence"};
        edge.exact_spline=kernel::BSplineGeometry{1,{a,b},{0,0,1,1},{1,4}};
        edge.points={{800,900,1000},{801,902,1003}};g.edges.push_back(edge);
    }
    return {"occurrence",id,axis?"axis":"edge"};
}
void fixed(document::Placement& p,const kernel::ViewerReferenceGeometry& g) {
    check(document::resolve_placement(p,g),"Distance placement did not solve");
    const auto json=nlohmann::json(p).dump();
    for(unsigned repeat=0;repeat<12;++repeat) {
        document::PlacementReferenceGeometryIndex index(g,p.references);
        check(document::resolve_placement(p,index.select(p.references)),"Indexed distance failed");
        if(nlohmann::json(p).dump()!=json)std::cerr<<nlohmann::json::diff(nlohmann::json::parse(json),nlohmann::json(p)).dump()<<'\n';
        check(nlohmann::json(p).dump()==json,"Repeated distance solve changed the native definition");
    }
    auto reopened=nlohmann::json::parse(json).get<document::Placement>();
    check(document::resolve_placement(reopened,g)&&nlohmann::json(reopened).dump()==json,"Distance side changed on native reopen");
}
void rational_projection() {
    kernel::BSplineGeometry c{1,{{-10,2,7},{30,14,-3}},{0,0,1,1},{1,4}};
    for(double f:{0.,.1,.5,.9,1.}) {
        const kernel::Vec3 p{-10+40*f,2+12*f,7-10*f};
        const auto q=kernel::project_bspline(c,p);
        near(q.point.x,p.x,1e-12);near(q.point.y,p.y,1e-12);near(q.point.z,p.z,1e-12);
        near(q.parameter,f/(4-3*f),1e-12);
    }
}
void matrix() {
    unsigned count=0;
    for(bool axis:{false,true})for(unsigned order=0;order<6;++order) {
        kernel::ViewerReferenceGeometry g;
        std::vector<document::ConstructionReference> refs{plane(g,"plane",{0,0,1}),
            line(g,"x",{-100,0,0},{100,0,0},axis),line(g,"y",{0,-100,0},{0,100,0},axis)};
        check(document::set_placement_perpendicular_distance(refs[1],refs,g,{4,5,0}),"X distance entry failed");
        check(document::set_placement_perpendicular_distance(refs[2],refs,g,{4,5,0}),"Y distance entry failed");
        std::array<unsigned,3> permutation{0,1,2};for(unsigned k=0;k<order;++k)std::next_permutation(permutation.begin(),permutation.end());
        document::Placement p;p.x=4;p.y=5;for(auto i:permutation)p.references.push_back(refs[i]);
        fixed(p,g);
        for(double degrees:{0.,37.,134.,239.,0.})for(double distance:{5.,0.,-3.,7.}) {
            auto transformed=g;
            for(auto& edge:transformed.edges)for(auto& pole:edge.exact_spline->poles)pole=rotate(pole,degrees);
            for(auto& a:transformed.axes){a.point=rotate(a.point,degrees);a.direction=rotate(a.direction,degrees);}
            auto s=std::make_shared<kernel::SurfaceGeometry>(*transformed.triangle_references.front().surface);
            s->axis=rotate({0,0,1},degrees);s->radial=rotate({1,0,0},degrees);transformed.triangle_references.front().surface=s;
            for(auto& ref:p.references)if(ref.owner_id=="x")ref.offset=distance;
            fixed(p,transformed);
            const auto expected=rotate({4,distance,0},degrees);
            near(p.x,expected.x);near(p.y,expected.y);near(p.z,expected.z);
            check(document::point_constraint_remaining_dof(p.references,transformed,{p.x,p.y,p.z})==0,"Distance rank incorrect");
            ++count;
        }
        const auto retained=p;
        auto missing=g;if(axis)missing.axes.erase(missing.axes.begin());else missing.edges.erase(missing.edges.begin());
        check(!document::resolve_placement(p,missing),"Missing distance source accepted");
        near(p.x,retained.x,0);near(p.y,retained.y,0);near(p.z,retained.z,0);
        fixed(p,g);
    }
    std::cout<<"PASS "<<count<<" plane + edge/axis + edge/axis cases, all orders, rotations, signed and zero distances, fixed points and persistence.\n";
}
void curved() {
    kernel::ViewerReferenceGeometry g;
    std::vector<document::ConstructionReference> refs{plane(g,"xy",{0,0,1}),plane(g,"yz",{1,0,0},{4,0,0})};
    kernel::ViewerEdge edge;edge.reference={"curve","arc","occurrence"};
    edge.exact_spline=kernel::BSplineGeometry{2,{{10,0,0},{10,10,0},{0,10,0}},{0,0,0,1,1,1},{1,std::sqrt(.5),1}};
    edge.points={{-900,-800,-700},{900,800,700}};g.edges.push_back(edge);
    refs.push_back({"occurrence","curve","arc"});
    check(document::set_placement_perpendicular_distance(refs.back(),refs,g,{4,std::sqrt(209.),0}),"Arc distance entry failed");
    document::Placement p;p.x=4;p.y=std::sqrt(209.);p.references=refs;
    for(double offset:{5.,2.,0.,-2.,4.}) {
        p.references.back().offset=offset;fixed(p,g);
        near(p.x,4);near(p.z,0);near(std::hypot(p.x,p.y),10+offset);
        near(p.y,std::sqrt((10+offset)*(10+offset)-16));
    }
    std::cout<<"PASS exact rational arc + two planes with signed distances.\n";
}
void free_axis() {
    kernel::ViewerReferenceGeometry g;auto ref=line(g,"axis",{0,0,0},{0,0,1},true);
    check(document::set_placement_perpendicular_distance(ref,{},g,{3,4,8}),"Axis distance entry failed");
    document::Placement p;p.x=3;p.y=4;p.z=8;p.references={ref};
    for(double d:{5.,0.,-5.,2.,0.,5.}) {
        p.references[0].offset=d;fixed(p,g);near(p.x,.6*d);near(p.y,.8*d);near(p.z,8);
        check(document::point_constraint_remaining_dof(p.references,g,{p.x,p.y,p.z})==(d==0?1:2),"Free bearing rank changed");
    }
    for(double angle:{.4,1.3,2.4,3.8,5.7}) {
        p.x=5*std::cos(angle);p.y=5*std::sin(angle);fixed(p,g);
        near(p.x,5*std::cos(angle));near(p.y,5*std::sin(angle));
        p.references[0].offset=0.;fixed(p,g);p.references[0].offset=-5.;fixed(p,g);
        near(p.x,-5*std::cos(angle));near(p.y,-5*std::sin(angle));
        p.references[0].offset=5.;fixed(p,g);
    }
}
void dragging() {
    const auto calculations=kernel::body_calculation_count.load();
    const auto started=std::chrono::steady_clock::now();
    for(bool axis:{false,true}) {
        kernel::ViewerReferenceGeometry g;
        auto ref=line(g,"source",{0,0,-100},{0,0,100},axis);
        check(document::set_placement_perpendicular_distance(ref,{},g,{3,4,8}),"Drag distance entry failed");
        document::Placement p;p.x=3;p.y=4;p.z=8;p.references={ref};p.value_locks.insert("z");
        for(unsigned i=0;i<80;++i) {
            const double a=.2+i*.14;
            const auto q=document::project_placement_origin_drag(p,g,{10*std::cos(a),10*std::sin(a),17});
            check(q.has_value(),"Radial distance drag rejected allowed motion");
            near(q->x,5*std::cos(a));near(q->y,5*std::sin(a));near(q->z,8);
            p.x=q->x;p.y=q->y;p.z=q->z;fixed(p,g);
            const auto dims=document::container_placement_dimensions("target",p,g);
            const auto d=std::ranges::find_if(dims,[](const auto& d){return d.reference.semantic_key=="parameter:placement:reference_offset:0";});
            check(d!=dims.end(),"Perpendicular dimension missing");
            near(d->witness_first.x,0);near(d->witness_first.y,0);near(d->witness_first.z,8);
            near(d->witness_second.x,p.x);near(d->witness_second.y,p.y);near(d->value,5);
            p.references[0].offset=0.;fixed(p,g);p.references[0].offset=-5.;fixed(p,g);
            near(p.x,-5*std::cos(a));near(p.y,-5*std::sin(a));
            p.references[0].offset=5.;fixed(p,g);
        }
        auto plane_ref=plane(g,"stop",{0,0,1},{0,0,8});
        auto second=plane(g,"bearing",{1,0,0},{p.x,0,0});p.references.push_back(plane_ref);p.references.push_back(second);
        fixed(p,g);const auto q=document::project_placement_origin_drag(p,g,{100,100,100});
        check(q.has_value(),"Fully constrained drag rejected its unchanged position");
        near(q->x,p.x);near(q->y,p.y);near(q->z,p.z);
    }
    check(kernel::body_calculation_count.load()==calculations,"Distance interaction called the solid kernel");
    std::cout<<"PASS 160 exact radial drags, coordinate locks, zero/sign edits and dimension witnesses: "
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<" ms.\n";
}
void invalid_supports() {
    kernel::ViewerReferenceGeometry g;
    std::vector<document::ConstructionReference> refs{plane(g,"xy",{0,0,1}),plane(g,"stop",{1,0,0},{12,0,0}),
        line(g,"short",{-10,0,0},{10,0,0})};
    check(document::set_placement_perpendicular_distance(refs.back(),refs,g,{0,3,0}),"Finite distance entry failed");
    document::Placement p;p.y=3;p.references=refs;const auto initial=p;
    check(!document::resolve_placement(p,g),"Nonperpendicular clamped endpoint accepted");
    near(p.x,initial.x,0);near(p.y,initial.y,0);near(p.z,initial.z,0);
    p=initial;p.references.pop_back();p.references.push_back(refs.back());
    g.edges[0].exact_spline.reset();check(!document::resolve_placement(p,g),"Display chord became a distance support");
    g.edges.clear();line(g,"short",{-10,0,0},{10,0,0});g.edges.push_back(g.edges.front());
    g.edges.back().exact_spline->poles[0].y=5;
    check(!document::resolve_placement(p,g),"Ambiguous authored descendants accepted");
    auto encoded=nlohmann::json(initial);encoded["references"][2]["perpendicular_distance"]["direction"]={1,0,1};
    bool rejected=false;try{static_cast<void>(encoded.get<document::Placement>());}catch(const std::exception&){rejected=true;}
    check(rejected,"Invalid persisted radial side accepted");
}
}
int main(){try{rational_projection();matrix();curved();free_axis();dragging();invalid_supports();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
