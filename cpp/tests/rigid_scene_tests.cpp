#include <zima/viewer/rigid_scene.hpp>
#include <chrono>
#include <iostream>
#include <numbers>
#include <set>
#include <tuple>

using namespace zima;
namespace {
using kernel::Vec3;
using kernel::RigidTransform;
using viewer::RigidScene;
void check(bool value,const char* text) {if(!value)throw std::runtime_error(text);}
Vec3 plus(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
void near(Vec3 a,Vec3 b) {check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-8,"Rigid transform differs from independently transformed geometry");}
std::shared_ptr<const kernel::ViewerMesh> geometry() {
    auto mesh=std::make_shared<kernel::ViewerMesh>();
    mesh->vertices={{-3,-2,0},{3,-2,0},{3,2,0},{-3,2,0}};
    mesh->triangles={0,1,2,0,2,3};
    mesh->triangle_references.resize(2,{"body","face","5:child"});
    mesh->edges={{{{-3,-2,0},{3,-2,0}},{"sketch","segment:1","5:child"}},
        {{{-3,2,0},{3,2,0}},{"sketch","segment:2","5:child"}}};
    mesh->points={{{1,0,0},{"point","point","5:child"}}};
    mesh->axes={{{0,0,0},{0,1,0},4,{"axis","axis","5:child"}}};
    return mesh;
}
// CPU oracle intentionally republishes transformed coordinates, as the ordinary
// viewer does. The production motion path must never do this per frame.
kernel::ViewerMesh flatten(const RigidScene& scene) {
    kernel::ViewerMesh out;
    for(std::size_t i=0;i<scene.instances().size();++i) {
        const auto& item=scene.instances()[i];const auto& source=item.geometry->mesh();const auto& pose=scene.poses()[i];
        const auto vertex_offset=static_cast<std::uint32_t>(out.vertices.size());
        for(auto p:source.vertices)out.vertices.push_back(pose.point(p));
        for(auto t:source.triangles)out.triangles.push_back(t+vertex_offset);
        for(auto face:source.triangle_references) {face.instance_path=item.instance_path+face.instance_path;out.triangle_references.push_back(std::move(face));}
        for(auto edge:source.edges) {for(auto& p:edge.points)p=pose.point(p);edge.reference.instance_path=item.instance_path+edge.reference.instance_path;out.edges.push_back(std::move(edge));}
        for(auto point:source.points) {point.position=pose.point(point.position);point.reference.instance_path=item.instance_path+point.reference.instance_path;out.points.push_back(std::move(point));}
        for(auto axis:source.axes) {axis.point=pose.point(axis.point);axis.direction=pose.direction(axis.direction);axis.reference.instance_path=item.instance_path+axis.reference.instance_path;out.axes.push_back(std::move(axis));}
    }
    return out;
}
template<class A,class B> void same_hits(const A& transformed,const B& flattened) {
    check(transformed.size()==flattened.size(),"Inverse-ray candidate count differs from flattened publication");
    for(const auto& hit:transformed) {
        const auto found=std::ranges::find_if(flattened,[&](const auto& other){return other.reference==hit.candidate.reference;});
        check(found!=flattened.end(),"Inverse ray changed full occurrence/reference identity");
        check(std::abs(hit.candidate.distance-found->distance)<2e-8,"Inverse ray changed the hit depth parameter");
    }
}
void matrix() {
    const auto mesh=geometry();const auto original_vertices=mesh->vertices;
    auto prepared=std::make_shared<const viewer::RigidSceneGeometry>(mesh);
    RigidScene scene({{"1:a",prepared,{}},{"1:b",prepared,{{1,0,0,0,1,0,0,0,1},{0,0,-8}}}});
    const auto* poses=scene.poses().data();const auto trees=prepared->index().spatial_tree_build_count();
    std::size_t queries=0;
    for(int step=0;step<360;++step) {
        const double a=step*2.;
        const RigidTransform parent{kernel::inertia_frame({17,31,-13}),{19,-32,7}};
        const RigidTransform first=parent*RigidTransform{kernel::inertia_frame({a*.3,a*.7,a}),{std::sin(a)*20,4,0}};
        const RigidTransform second=first*RigidTransform{kernel::inertia_frame({0,0,step%2?0.:27.}),{0,0,-8}};
        check(scene.set_poses(std::array{first,second}),"Valid rigid motion rejected");
        const auto baseline=flatten(scene);const viewer::PickingIndex oracle_index(baseline);
        for(double ray_scale:{.2,1.,7.})for(const auto target:{Vec3{1,0,0},Vec3{0,-2,0},Vec3{0,1,0},Vec3{.5,.5,0},Vec3{12,0,0}}) {
            const auto o=first.point(plus(target,{0,0,23})),d=first.direction({0,0,-ray_scale});
            // A ray exactly on a raster triangle border has no stable inside
            // classification under rounded transforms. Edge tests own it.
            if(target.y!=-2)same_hits(scene.faces(o,d),viewer::ordered_ray_candidates(baseline,o,d,true,&oracle_index));
            same_hits(scene.edges(o,d,.03),viewer::ordered_edge_candidates(baseline,o,d,.03,&oracle_index));
            same_hits(scene.points(o,d,.03),viewer::ordered_vertex_candidates(baseline,o,d,.03));
            same_hits(scene.axes(o,d,.03),viewer::ordered_axis_candidates(baseline,o,d,.03));
            ++queries;
        }
        for(const auto p:baseline.vertices) {
            const auto bounds=scene.bounds();check(bounds.valid&&p.x>=bounds.minimum.x-1e-9&&p.x<=bounds.maximum.x+1e-9&&p.y>=bounds.minimum.y-1e-9&&p.y<=bounds.maximum.y+1e-9&&p.z>=bounds.minimum.z-1e-9&&p.z<=bounds.maximum.z+1e-9,"Moving bounds exclude displayed geometry");
        }
        const Vec3 point{11,-7,42};near(first.inverse_point(first.point(point)),point);
        near((first*second).point(point),first.point(second.point(point)));
        near((parent*first*parent.inverse()).point(parent.point(point)),parent.point(first.point(point)));
        near(first.inverse().point(first.point(point)),point);
        const auto revision=scene.revision();check(scene.set_poses(scene.poses())&&scene.revision()==revision,"Unchanged poses invalidated scene");
    }
    check(scene.poses().data()==poses&&trees==prepared->index().spatial_tree_build_count()&&mesh->vertices==original_vertices,"Motion rebuilt a spatial tree, copied poses or changed immutable source");
    // Both repeated source occurrences survive exact coincidence in stable order.
    check(scene.set_poses(std::array{RigidTransform{},RigidTransform{}}),"Coincident pose rejected");
    const auto coincident=scene.faces({0,0,10},{0,0,-1});
    check(coincident.size()==2&&coincident[0].instance==0&&coincident[1].instance==1&&coincident[0].candidate.reference.instance_path=="1:a5:child"&&coincident[1].candidate.reference.instance_path=="1:b5:child","Coincident repeated Parts merged or exchanged identity");
    scene.reset();const auto front=scene.faces({0,0,10},{0,0,-1});
    check(front.size()==2&&front[0].candidate.distance<front[1].candidate.distance,"Overlapping depth order failed");
    const auto revision=scene.revision();scene.reset();check(revision==scene.revision(),"Unchanged Reset performed work");
    const auto before=scene.poses();
    for(int kind=0;kind<5;++kind) {
        auto invalid=before;invalid[0].translation.x=42;
        if(kind==0)invalid[1].rotation[0]=2; // Scale.
        if(kind==1)invalid[1].rotation[1]=.1; // Shear.
        if(kind==2)invalid[1].rotation[0]=-1; // Reflection.
        if(kind==3)invalid[1].rotation[0]=NAN;
        if(kind==4)invalid[1].translation.x=INFINITY;
        check(!scene.set_poses(invalid)&&scene.poses()==before&&scene.revision()==revision,"Invalid pose partially published");
    }
    check(!scene.set_poses(std::span<const RigidTransform>{})&&scene.poses()==before,"Partial pose update accepted");
    check(scene.faces({NAN,0,1},{0,0,-1}).empty()&&scene.faces({0,0,1},{0,0,0}).empty()&&scene.edges({0,0,1},{0,0,-1},NAN).empty(),"Invalid ray/tolerance accepted");
    bool duplicate=false;try {RigidScene invalid({{"1:a",prepared,{}},{"1:a",prepared,{}}});}catch(const std::invalid_argument&){duplicate=true;}
    check(duplicate,"Duplicate instance accepted");
    auto anonymous=std::make_shared<kernel::ViewerMesh>(*mesh);
    for(auto& face:anonymous->triangle_references)face={};
    auto anonymous_geometry=std::make_shared<const viewer::RigidSceneGeometry>(anonymous);
    RigidScene anonymous_scene({{"4:part",anonymous_geometry,{}}});
    const auto anonymous_hits=anonymous_scene.faces({0,0,10},{0,0,-1});
    check(anonymous_hits.size()==1&&!anonymous_hits[0].candidate.reference.valid()&&anonymous_hits[0].candidate.reference.instance_path=="4:part","Display-only surfaces lost occurrence selection or became native references");
    check(viewer::ordered_ray_candidates(*anonymous,{0,0,10},{0,0,-1}).empty(),"Ordinary ray began offering invalid native topology");
    std::cout<<"Rigid scene: "<<queries<<" rays, four primitive kinds, rotated/nested/repeated source identities, inverse and composed frames, conservative bounds, atomic failure and no-op Reset passed\n";
}
void benchmark() {
    auto prepared=std::make_shared<const viewer::RigidSceneGeometry>(geometry());
    for(std::size_t count:{100,1000,10000}) {
        std::vector<viewer::RigidSceneInstance> instances;
        for(std::size_t i=0;i<count;++i) {
            const auto id=std::to_string(i);
            instances.push_back({std::to_string(id.size())+":"+id,prepared,{{1,0,0,0,1,0,0,0,1},{double(i%100)*10,double(i/100)*10,0}}});
        }
        RigidScene scene(std::move(instances));auto poses=scene.poses();
        double move_ms=0,ray_ms=0;
        for(int frame=0;frame<60;++frame) {
            for(std::size_t i=0;i<std::min<std::size_t>(20,count);++i)poses[i].rotation=kernel::inertia_frame({0,0,double(frame)});
            auto start=std::chrono::steady_clock::now();check(scene.set_poses(poses),"Benchmark motion failed");
            move_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            start=std::chrono::steady_clock::now();const auto hits=scene.faces({1,1,30},{0,0,-1});
            check(hits.size()==1,"Benchmark picked a wrong instance");
            ray_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        }
        std::cout<<count<<" shared occurrences, one prepared source/BVH, mean pose publication "<<move_ms/60<<" ms, face ray "<<ray_ms/60<<" ms (CPU only)\n";
    }
}
}
int main() {try {matrix();benchmark();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
