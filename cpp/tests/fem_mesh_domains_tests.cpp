#include "../app/fem_mesh_domains.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejected(F action){bool failed=false;try{action();}catch(const std::runtime_error&){failed=true;}check(failed,"Invalid domain assignment accepted");}
struct Fixture {app::FemVolumeMesh mesh;app::FemMeshDomains domains;};
Fixture fixture(document::FemElementOrder order) {
    Fixture value;auto& mesh=value.mesh;mesh.order=order;
    mesh.surface.vertices={{0,0,0},{1,0,0},{0,1,0},{0,0,1},{0,0,-1}};
    mesh.tetrahedra={{{0,1,2,3}},{{0,2,1,4}}};
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> mids;
    const auto midpoint=[&](auto a,auto b) {
        const auto key=std::minmax(a,b);
        if(const auto found=mids.find(key);found!=mids.end())return found->second;
        const auto p=mesh.surface.vertices[a],q=mesh.surface.vertices[b];
        const auto index=static_cast<std::uint32_t>(mesh.surface.vertices.size());
        mesh.surface.vertices.push_back({(p.x+q.x)/2,(p.y+q.y)/2,(p.z+q.z)/2});mids.emplace(key,index);return index;
    };
    const bool quadratic=order==document::FemElementOrder::Quadratic;
    if(quadratic)for(auto& cell:mesh.tetrahedra) {
        constexpr unsigned edges[6][2]={{0,1},{1,2},{2,0},{0,3},{2,3},{1,3}};
        for(unsigned i=0;i<6;++i)cell[4+i]=midpoint(cell[edges[i][0]],cell[edges[i][1]]);
    }
    app::FemMeshConditionRegion surface{document::FemRegionKind::Surface,{},{}};
    std::array<std::uint32_t,6> face{0,1,2};
    if(quadratic)for(unsigned i=0;i<3;++i)face[3+i]=midpoint(face[i],face[(i+1)%3]);
    surface.elements={face};mesh.condition_regions.emplace("upper",surface);mesh.condition_regions.emplace("lower",surface);mesh.condition_regions.emplace("both",surface);
    app::FemMeshConditionRegion point{document::FemRegionKind::Point,{0},{{{0}}}};
    mesh.condition_regions.emplace("point",point);
    app::FemMeshConditionRegion curve{document::FemRegionKind::Curve,{},{}};
    std::array<std::uint32_t,6> edge{0,1};if(quadratic)edge[2]=midpoint(0u,1u);curve.elements={edge};
    mesh.condition_regions.emplace("curve",curve);
    value.domains.element_regions={0,1};value.domains.region_bodies={0,1};
    value.domains.condition_bodies={{"upper",{0}},{"lower",{1}},{"both",{0,1}},{"point",{0,1}},{"curve",{0,1}}};
    return value;
}
std::size_t common_nodes(const app::FemVolumeMesh& mesh) {
    const auto count=mesh.order==document::FemElementOrder::Quadratic?10:4;
    std::set<std::uint32_t> a(mesh.tetrahedra[0].begin(),mesh.tetrahedra[0].begin()+count);
    std::size_t result=0;for(int i=0;i<count;++i)result+=a.contains(mesh.tetrahedra[1][i]);return result;
}
void exterior(const app::FemVolumeMesh& mesh,unsigned face_count) {
    const bool quadratic=mesh.order==document::FemElementOrder::Quadratic;
    check(mesh.surface.triangles.size()==face_count*3*(quadratic?4:1),"Wrong exterior surface");
    check(mesh.surface_elements.size()*3==mesh.surface.triangles.size(),"Missing surface owners");
    double volume=0;
    for(std::size_t i=0;i<mesh.surface_elements.size();++i) {
        const auto a=mesh.surface.vertices[mesh.surface.triangles[3*i]],b=mesh.surface.vertices[mesh.surface.triangles[3*i+1]],c=mesh.surface.vertices[mesh.surface.triangles[3*i+2]];
        volume+=(a.x*(b.y*c.z-b.z*c.y)+a.y*(b.z*c.x-b.x*c.z)+a.z*(b.x*c.y-b.y*c.x))/6;
    }
    check(std::abs(volume-1./3)<1e-14,"Exterior orientation/volume changed");
}
void run(document::FemElementOrder order) {
    const bool quadratic=order==document::FemElementOrder::Quadratic;
    auto f=fixture(order);const auto original=f.mesh.tetrahedra;
    const auto separate=app::partition_fem_mesh_domains(f.mesh,f.domains);
    check(separate.surface.vertices.size()==(quadratic?20:8)&&common_nodes(separate)==0,"Touching Bodies were implicitly bonded");
    exterior(separate,8);
    check(separate.condition_regions.at("upper").surface_owners==std::vector<std::size_t>{0},"Upper material side lost");
    check(separate.condition_regions.at("lower").surface_owners==std::vector<std::size_t>{1},"Lower material side lost");
    check(separate.condition_regions.at("both").elements.size()==2,"Two interface sides collapsed");
    check(separate.condition_regions.at("point").nodes.size()==2,"Independent point DOFs collapsed");
    check(separate.condition_regions.at("curve").nodes.size()==(quadratic?6:4),"Independent curve DOFs collapsed");
    f.domains.bonded_bodies={{{0,1}}};
    const auto bonded=app::partition_fem_mesh_domains(f.mesh,f.domains);
    check(bonded.surface.vertices.size()==(quadratic?14:5)&&common_nodes(bonded)==(quadratic?6:3),"Explicit face bond did not join all interface DOFs");
    exterior(bonded,6);
    check(bonded.condition_regions.at("both").surface_owners==std::vector<std::size_t>{0,1},"Bond removed pressure-side identity");
    check(bonded.condition_regions.at("point").nodes.size()==1,"Bonded point is duplicated");
    check(bonded.condition_regions.at("curve").nodes.size()==(quadratic?3:2),"Bonded curve nodes are duplicated");
    const auto repeated=app::partition_fem_mesh_domains(f.mesh,f.domains);
    check(repeated.tetrahedra==bonded.tetrahedra&&repeated.surface.triangles==bonded.surface.triangles,"Mesh partition is nondeterministic");
    check(f.mesh.tetrahedra==original&&f.mesh.surface.vertices.size()==(quadratic?14:5),"Input mesh was modified");
    // The common triangle covers only half this strip. A partial joint must
    // fail even if every node of the common triangle lies on the right plane.
    f.domains.bonded_bodies.clear();
    f.domains.weld_interfaces.push_back({1,0,{{0,0,0},{1,0,0},{0,1,0}}});
    bool incomplete=false;
    try {static_cast<void>(app::partition_fem_mesh_domains(f.mesh,f.domains));}
    catch(const std::runtime_error& e) {
        incomplete=std::string_view(e.what())=="The FEM mesh does not cover both contact faces of every weld segment.";
    }
    check(incomplete,"A partially covered weld contact was accepted");
    f.domains.weld_interfaces.clear();
    f.domains.region_bodies={0,0};
    for(auto& [id,targets]:f.domains.condition_bodies)targets={0};
    check(common_nodes(app::partition_fem_mesh_domains(f.mesh,f.domains))==0,"Separate solids in one Body implicitly bonded");
    f=fixture(order);f.domains.element_regions.pop_back();rejected([&]{static_cast<void>(app::partition_fem_mesh_domains(f.mesh,f.domains));});
    f=fixture(order);f.domains.element_regions[1]=2;rejected([&]{static_cast<void>(app::partition_fem_mesh_domains(f.mesh,f.domains));});
    f=fixture(order);f.domains.bonded_bodies={{{0,1}},{{1,0}}};rejected([&]{static_cast<void>(app::partition_fem_mesh_domains(f.mesh,f.domains));});
    f=fixture(order);f.domains.condition_bodies.at("upper")={5};rejected([&]{static_cast<void>(app::partition_fem_mesh_domains(f.mesh,f.domains));});
    // Sharing only an edge or a point cannot produce a mechanical surface bond.
    for(unsigned shared: {1u,2u}) {
        f=fixture(order);f.mesh.condition_regions.clear();f.domains.condition_bodies.clear();f.domains.bonded_bodies={{{0,1}}};
        auto& cell=f.mesh.tetrahedra[1];const unsigned size=quadratic?10:4;
        for(unsigned i=shared;i<size;++i) {const auto vertex=f.mesh.surface.vertices[cell[i]];cell[i]=static_cast<std::uint32_t>(f.mesh.surface.vertices.size());f.mesh.surface.vertices.push_back(vertex);}
        rejected([&]{static_cast<void>(app::partition_fem_mesh_domains(f.mesh,f.domains));});
    }
}
}
int main(){try{run(document::FemElementOrder::Linear);run(document::FemElementOrder::Quadratic);std::cout<<"FEM domain partition: independent solids, explicit face bonds, side ownership and T4/T10 passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
