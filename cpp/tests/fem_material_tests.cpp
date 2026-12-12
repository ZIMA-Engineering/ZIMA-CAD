#include "../app/fem_linear_statics.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
#include <tuple>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const char* message){check(std::abs(a-b)<=tolerance,message);}
struct Bar {
    app::FemVolumeMesh mesh;
    document::FemDefinition definition;
    std::vector<app::FemElasticMaterial> materials;
};
Bar bar(document::FemElementOrder order,bool connected) {
    Bar result;result.mesh.order=order;
    auto& mesh=result.mesh;
    std::map<std::tuple<unsigned,unsigned,unsigned,unsigned>,std::uint32_t> corners;
    const auto node=[&](unsigned domain,unsigned x,unsigned y,unsigned z) {
        const auto key=std::tuple{connected?0u:domain,x,y,z};
        if(const auto found=corners.find(key);found!=corners.end())return found->second;
        const auto id=static_cast<std::uint32_t>(mesh.surface.vertices.size());
        mesh.surface.vertices.push_back({double(x),double(y),double(z)});corners.emplace(key,id);return id;
    };
    std::array<std::uint32_t,4> end{};
    // Two unit bars in series. Six affine tetrahedra tile each cube exactly.
    constexpr unsigned cells[6][4]={{0,1,2,6},{0,2,3,6},{0,3,7,6},{0,7,4,6},{0,4,5,6},{0,5,1,6}};
    for(unsigned domain=0;domain<2;++domain) {
        const std::array nodes{node(domain,domain,0,0),node(domain,domain+1,0,0),
            node(domain,domain+1,1,0),node(domain,domain,1,0),node(domain,domain,0,1),
            node(domain,domain+1,0,1),node(domain,domain+1,1,1),node(domain,domain,1,1)};
        for(const auto& indices:cells) {
            std::array<std::uint32_t,10> cell{};
            for(unsigned i=0;i<4;++i)cell[i]=nodes[indices[i]];
            mesh.tetrahedra.push_back(cell);result.materials.push_back({domain?2000.:1000.,0});
        }
        if(domain==1)end={nodes[1],nodes[2],nodes[6],nodes[5]};
    }
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> midsides;
    const auto midpoint=[&](std::uint32_t a,std::uint32_t b) {
        const auto key=std::minmax(a,b);
        if(const auto found=midsides.find(key);found!=midsides.end())return found->second;
        const auto p=mesh.surface.vertices[a],q=mesh.surface.vertices[b];
        const auto id=static_cast<std::uint32_t>(mesh.surface.vertices.size());
        mesh.surface.vertices.push_back({(p.x+q.x)/2,(p.y+q.y)/2,(p.z+q.z)/2});midsides.emplace(key,id);return id;
    };
    if(order==document::FemElementOrder::Quadratic)for(auto& cell:mesh.tetrahedra) {
        constexpr unsigned edges[6][2]={{0,1},{1,2},{2,0},{0,3},{2,3},{1,3}};
        for(unsigned i=0;i<6;++i)cell[4+i]=midpoint(cell[edges[i][0]],cell[edges[i][1]]);
    }
    app::FemMeshConditionRegion fixed{document::FemRegionKind::Point,{},{}};
    for(std::uint32_t i=0;i<mesh.surface.vertices.size();++i)
        if(mesh.surface.vertices[i].x==0)fixed.nodes.push_back(i);
    mesh.condition_regions.emplace("fixed",std::move(fixed));
    app::FemMeshConditionRegion loaded{document::FemRegionKind::Surface,{},{}};
    for(const std::array<std::uint32_t,3> triangle:{std::array{end[0],end[1],end[2]},std::array{end[0],end[2],end[3]}}) {
        std::array<std::uint32_t,6> face{triangle[0],triangle[1],triangle[2]};
        if(order==document::FemElementOrder::Quadratic)
            for(unsigned i=0;i<3;++i)face[3+i]=midpoint(triangle[i],triangle[(i+1)%3]);
        loaded.elements.push_back(face);
    }
    mesh.condition_regions.emplace("load",std::move(loaded));
    document::FemCondition constraint;constraint.id="fixed";constraint.name="Fixed end";
    document::FemCondition load;load.id="load";load.name="End traction";
    load.kind=document::FemConditionKind::Pressure;load.region=document::FemRegionKind::Surface;
    load.pressure_MPa=10;load.pressure_reversed=true;load.placement.reference_valid=true;
    result.definition.conditions={constraint,load};return result;
}
void interface_pressure(document::FemElementOrder order) {
    for(unsigned side=0;side<2;++side) {
        auto fixture=bar(order,true);
        auto& region=fixture.mesh.condition_regions.at("load");
        region.elements.clear();
        for(std::size_t index=6*side;index<6*(side+1);++index) {
            const auto& cell=fixture.mesh.tetrahedra[index];
            std::array<std::uint32_t,6> face{};unsigned count=0;
            for(unsigned i=0;i<4;++i)if(fixture.mesh.surface.vertices[cell[i]].x==1)face[count++]=cell[i];
            if(count!=3)continue;
            if(order==document::FemElementOrder::Quadratic) {
                constexpr unsigned edges[6][2]={{0,1},{1,2},{2,0},{0,3},{2,3},{1,3}};
                for(unsigned i=0;i<3;++i) {
                    bool found=false;
                    for(unsigned j=0;j<6;++j)if(std::minmax(face[i],face[(i+1)%3])==std::minmax(cell[edges[j][0]],cell[edges[j][1]])) {
                        face[3+i]=cell[4+j];found=true;break;
                    }
                    check(found,"Missing interface midside node");
                }
            }
            region.elements.push_back(face);region.surface_owners.push_back(index);
        }
        check(region.elements.size()==2,"Expected two interface triangles");
        const auto result=app::solve_fem_linear_statics_materials(fixture.mesh,fixture.definition,fixture.materials);
        const double sign=side==0?1.:-1.;
        for(std::size_t i=0;i<result.displacement.size();++i)
            near(result.displacement[i].x,sign*.01*std::min(1.,fixture.mesh.surface.vertices[i].x),2e-8,"Interface pressure changed material side");
        const auto stress=app::fem_element_stresses_materials(fixture.mesh,result.displacement,fixture.materials);
        for(std::size_t i=0;i<stress.size();++i)
            near(stress[i].components_MPa[0],i<6?sign*10:0,2e-5,"Interface pressure stress balance");
        for(unsigned invalid=0;invalid<3;++invalid) {
            auto broken=fixture;
            auto& owners=broken.mesh.condition_regions.at("load").surface_owners;
            if(invalid==0)owners.clear();
            else if(invalid==1)owners.pop_back();
            else owners[0]=broken.mesh.tetrahedra.size();
            bool rejected=false;try{static_cast<void>(app::solve_fem_linear_statics_materials(broken.mesh,broken.definition,broken.materials));}
            catch(const std::runtime_error& error){rejected=std::string_view(error.what())=="The FEM pressure region has no unambiguous surface normal.";}
            check(rejected,"Ambiguous or invalid interface pressure ownership accepted");
        }
    }
}
void materials() {
    for(const auto order:{document::FemElementOrder::Linear,document::FemElementOrder::Quadratic}) {
        interface_pressure(order);
        const auto fixture=bar(order,true);
        const auto result=app::solve_fem_linear_statics_materials(fixture.mesh,fixture.definition,fixture.materials);
        // Independent axial solution: u = integral(p/E dx), sigma_x = p,
        // and no lateral strain because both Poisson ratios are zero.
        for(std::size_t i=0;i<result.displacement.size();++i) {
            const auto x=fixture.mesh.surface.vertices[i].x;
            near(result.displacement[i].x,.01*std::min(x,1.)+.005*std::max(x-1,0.),2e-8,"Two-material axial displacement");
            near(result.displacement[i].y,0,2e-8,"Unexpected lateral displacement");
            near(result.displacement[i].z,0,2e-8,"Unexpected lateral displacement");
        }
        double reaction=0;for(const auto& r:result.reaction)reaction+=r.x;
        near(reaction,-10,2e-5,"Two-material reaction balance");
        const auto stresses=app::fem_element_stresses_materials(fixture.mesh,result.displacement,fixture.materials);
        for(const auto& stress:stresses) {
            near(stress.components_MPa[0],10,2e-5,"Two-material stress");
            for(unsigned i=1;i<6;++i)near(stress.components_MPa[i],0,2e-5,"Unexpected transverse/shear stress");
        }
        const app::FemElasticMaterial material{210000,.3};
        const std::vector uniform(fixture.materials.size(),material);
        const auto scalar=app::solve_fem_linear_statics(fixture.mesh,fixture.definition,material);
        const auto expanded=app::solve_fem_linear_statics_materials(fixture.mesh,fixture.definition,uniform);
        check(scalar.displacement==expanded.displacement&&scalar.reaction==expanded.reaction&&
            scalar.element_von_mises_MPa==expanded.element_von_mises_MPa,"Uniform-material path changed");
        for(const auto invalid:std::vector<std::vector<app::FemElasticMaterial>>{{},{material,material}}) {
            bool rejected=false;try{static_cast<void>(app::solve_fem_linear_statics_materials(fixture.mesh,fixture.definition,invalid));}
            catch(const std::runtime_error&){rejected=true;}
            check(rejected,"Invalid material cardinality accepted");
        }
        auto invalid=fixture.materials;invalid.back().young_MPa=-1;
        bool rejected=false;try{static_cast<void>(app::solve_fem_linear_statics_materials(fixture.mesh,fixture.definition,invalid));}
        catch(const std::runtime_error&){rejected=true;}
        check(rejected,"Invalid later material accepted");
        const auto separate=bar(order,false);
        rejected=false;try{static_cast<void>(app::solve_fem_linear_statics_materials(separate.mesh,separate.definition,separate.materials));}
        catch(const std::runtime_error& error){rejected=std::string_view(error.what())=="The FEM constraints leave rigid-body motion.";}
        check(rejected,"Coincident disconnected bodies acquired an implicit bond");
    }
}
}
int main(){try{materials();std::cout<<"FEM material ownership: T4/T10 axial equations, reactions, stresses, uniform equivalence and disconnected bodies passed\n";return 0;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
