#include "profile_solid_fixture.hpp"
#include "../app/fem_linear_statics.hpp"
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double actual,double expected,double tolerance,const char* message){if(std::abs(actual-expected)>tolerance){std::cerr<<message<<": "<<actual<<" != "<<expected<<'\n';throw std::runtime_error(message);}}
kernel::BodyResult box() {
    kernel::OcctKernel engine;auto doc=document::PartDocument::create_default();
    doc.history={test::rectangular_feature(doc,{2,2,2})};
    return workspace::calculate_part_with_resolved_references(engine,doc).back();
}
document::FemRegionReference cap(const kernel::BodyResult& body,double z) {
    for(std::size_t t=0;t<body.mesh.triangle_references.size();++t) {
        bool match=true;for(unsigned i=0;i<3;++i)match&=std::abs(body.mesh.vertices[body.mesh.triangles[3*t+i]].z-z)<1e-8;
        if(match){const auto& f=body.mesh.triangle_references[t];return {f.owner_id,f.semantic_key,f.instance_path};}
    }
    throw std::runtime_error("Missing cap reference");
}
kernel::BodyResult compound(const kernel::BodyResult& a,kernel::BodyResult b,kernel::Vec3 shift={0,0,2}) {
    b.kernel_placements.push_back({shift,{}});
    kernel::BodyResult source;source.kernel_shape=kernel::kernel_body_compound;
    source.kernel_compound_bodies={"a","b"};source.body_outputs.emplace("a",a);source.body_outputs.emplace("b",std::move(b));return source;
}
std::size_t shared_nodes(const app::FemAssemblyVolumeMesh& mesh) {
    std::set<std::uint32_t> first,second;
    const unsigned size=mesh.mesh.order==document::FemElementOrder::Quadratic?10:4;
    for(std::size_t i=0;i<mesh.mesh.tetrahedra.size();++i) {
        check(mesh.element_bodies[i]<2,"Lost material ownership");auto& nodes=mesh.element_bodies[i]?second:first;
        nodes.insert(mesh.mesh.tetrahedra[i].begin(),mesh.mesh.tetrahedra[i].begin()+size);
    }
    std::size_t count=0;for(auto id:first)count+=second.contains(id);return count;
}
void run(const kernel::BodyResult& a,const kernel::BodyResult& b,document::FemElementOrder order) {
    const auto source=compound(a,b);
    document::FemDefinition def;def.mesh.order=order;def.mesh.maximum_size_mm=.9;
    document::FemCondition fixed;fixed.id="fixed";fixed.name="Fixed end";fixed.region=document::FemRegionKind::Surface;fixed.references={cap(a,-1)};
    document::FemCondition load;load.id="load";load.name="End traction";load.region=document::FemRegionKind::Surface;
    load.kind=document::FemConditionKind::Pressure;load.pressure_MPa=10;load.pressure_reversed=true;load.references={cap(b,1)};
    def.conditions={fixed,load};
    app::FemAssemblyMeshDefinition domains;domains.condition_bodies={{"fixed",{0}},{"load",{1}}};
    const auto separate=app::generate_fem_assembly_volume_mesh(source,def,domains);
    check(shared_nodes(separate)==0,"Touching sources were implicitly bonded");
    bool unsupported=false;try{static_cast<void>(app::solve_fem_linear_statics(separate.mesh,def,{1000,0}));}
    catch(const std::runtime_error& error){unsupported=std::string_view(error.what())=="The FEM constraints leave rigid-body motion.";}
    check(unsupported,"Unrestrained disconnected Body was solved");
    auto incorrect=domains;incorrect.condition_bodies["load"]={0};
    bool wrong_target=false;try{static_cast<void>(app::generate_fem_assembly_volume_mesh(source,def,incorrect));}
    catch(const std::runtime_error& error){wrong_target=std::string_view(error.what())=="The condition geometry is unavailable on the FEM source.";}
    check(wrong_target,"A face belonging to another selected Body was accepted");
    domains.bonded_bodies={{{0,1}}};
    const auto joined=app::generate_fem_assembly_volume_mesh(source,def,domains);
    check(shared_nodes(joined)>2,"Explicit bond did not join the common face");
    std::vector<app::FemElasticMaterial> materials;
    for(auto body:joined.element_bodies)materials.push_back({body?2000.:1000.,0});
    const auto result=app::solve_fem_linear_statics_materials(joined.mesh,def,materials);
    for(std::size_t i=0;i<joined.mesh.surface.vertices.size();++i) {
        const auto p=joined.mesh.surface.vertices[i];const auto u=result.displacement[i];
        near(u.z,.01*std::min(p.z+1,2.)+.005*std::max(p.z-1,0.),2e-7,"Two-material axial displacement");
        near(u.x,0,2e-7,"Spurious transverse displacement");near(u.y,0,2e-7,"Spurious transverse displacement");
    }
    double reaction=0;for(auto r:result.reaction)reaction+=r.z;near(reaction,-40,1e-5,"Reaction balance");
    for(auto stress:result.element_von_mises_MPa)near(stress,10,2e-4,"Axial material stress");
    for(unsigned side=0;side<2;++side) {
        auto interface=def;interface.conditions[1].references={side?cap(b,-1):cap(a,1)};
        domains.condition_bodies["load"]={side};
        const auto mesh=app::generate_fem_assembly_volume_mesh(source,interface,domains);
        const auto& region=mesh.mesh.condition_regions.at("load");
        check(region.elements.size()==region.surface_owners.size(),"Missing interface owners");
        for(auto owner:region.surface_owners)check(mesh.element_bodies.at(owner)==side,"Wrong pressure material side");
        std::vector<app::FemElasticMaterial> per_cell;for(auto body:mesh.element_bodies)per_cell.push_back({body?2000.:1000.,0});
        const auto solved=app::solve_fem_linear_statics_materials(mesh.mesh,interface,per_cell);
        const double sign=side?-1:1;
        for(std::size_t i=0;i<solved.displacement.size();++i)
            near(solved.displacement[i].z,sign*.01*std::min(mesh.mesh.surface.vertices[i].z+1,2.),2e-7,"Interface pressure side");
    }
    document::FemDefinition bare;bare.mesh=def.mesh;app::FemAssemblyMeshDefinition bonded;bonded.bonded_bodies={{{0,1}}};
    document::FemCondition point;point.id="point";point.name="Interface point";point.placement.z=1;
    auto point_definition=bare;point_definition.conditions={point};
    app::FemAssemblyMeshDefinition point_domains;point_domains.condition_bodies={{"point",{0,1}}};
    const auto point_mesh=app::generate_fem_assembly_volume_mesh(source,point_definition,point_domains);
    check(point_mesh.mesh.condition_regions.at("point").nodes.size()==2,"Placed point silently bonded touching material domains");
    point_domains.bonded_bodies={{{0,1}}};
    check(app::generate_fem_assembly_volume_mesh(source,point_definition,point_domains).mesh.condition_regions.at("point").nodes.size()==1,"Explicit bond did not join the embedded interface point");
    // A partial common surface is a valid explicit bond; a corner is not.
    check(shared_nodes(app::generate_fem_assembly_volume_mesh(compound(a,b,{1,0,2}),bare,bonded))>2,"Partial interface lost");
    for(auto offset:{kernel::Vec3{0,0,1},kernel::Vec3{2,2,2}}) {
        bool failed=false;try{static_cast<void>(app::generate_fem_assembly_volume_mesh(compound(a,b,offset),bare,bonded));}
        catch(const std::runtime_error& error){failed=std::string_view(error.what())==(offset.z==1?"FEM source Bodies overlap in volume.":"The bonded FEM Bodies have no common surface.");}
        check(failed,"Overlap or point-only bond was not rejected specifically");
    }
    // One authored compound Body containing distinct solids still has no bond.
    kernel::BodyResult outer;outer.kernel_shape=kernel::kernel_body_compound;outer.kernel_compound_bodies={"compound"};outer.body_outputs.emplace("compound",source);
    const auto one_body=app::generate_fem_assembly_volume_mesh(outer,bare,{});
    check(std::ranges::all_of(one_body.element_bodies,[](auto id){return id==0;}),"Compound material ownership changed");
    std::set<std::uint32_t> top,bottom;
    const unsigned size=order==document::FemElementOrder::Quadratic?10:4;
    for(const auto& cell:one_body.mesh.tetrahedra) {
        double z=0;for(unsigned i=0;i<4;++i)z+=one_body.mesh.surface.vertices[cell[i]].z;
        auto& nodes=z>4?top:bottom;nodes.insert(cell.begin(),cell.begin()+size);
    }
    for(auto node:top)check(!bottom.contains(node),"Compound solids were implicitly joined");
}
}
int main(){try{const auto a=box(),b=box();const auto calculations=kernel::body_calculation_count.load();const auto archive_a=a.kernel_shape,archive_b=b.kernel_shape;const auto started=std::chrono::steady_clock::now();run(a,b,document::FemElementOrder::Linear);run(a,b,document::FemElementOrder::Quadratic);check(kernel::body_calculation_count.load()==calculations&&a.kernel_shape==archive_a&&b.kernel_shape==archive_b,"Meshing changed or regenerated source geometry");std::cout<<"Assembly FEM native meshing: T4/T10, two materials, explicit/partial bonds, pressure sides, overlap/point-contact rejection and immutable sources passed in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<" s\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
