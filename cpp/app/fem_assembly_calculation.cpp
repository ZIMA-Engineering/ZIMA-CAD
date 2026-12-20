#include "fem_assembly_calculation.hpp"
#include <algorithm>

namespace zima::app {
FemAssemblyMeshDefinition fem_assembly_mesh_definition(const assembly::FemStudy& study,
        const workspace::AssemblyFemSources& sources) {
    assembly::validate_fem_study(study);
    const auto index=[&](const assembly::FemSourceSelection& source) {
        const auto found=std::ranges::find(sources.bodies,source,&workspace::AssemblyFemSourceBody::source);
        if(found==sources.bodies.end())
            throw std::invalid_argument("The Assembly FEM source is unavailable. Check its occurrence and Body selection.");
        return static_cast<std::size_t>(found-sources.bodies.begin());
    };
    FemAssemblyMeshDefinition result;
    for(const auto& bond:study.connections)result.bonded_bodies.push_back({index(bond.first),index(bond.second)});
    if(study.welds.size()!=sources.welds.size())throw std::invalid_argument("Invalid FEM weld selection or elastic properties.");
    for(std::size_t i=0;i<sources.welds.size();++i) {
        const auto& weld=sources.welds[i];
        if(weld.selection!=study.welds[i]||weld.segments.empty())
            throw std::invalid_argument("Invalid FEM weld selection or elastic properties.");
        for(const auto& segment:weld.segments)for(unsigned side=0;side<2;++side)
            result.weld_interfaces.push_back({sources.bodies.size()+i,weld.supports[side],segment[side]});
    }
    for(const auto& condition:study.conditions)if(!condition.targets.empty()) {
        auto& bodies=result.condition_bodies[condition.definition.id];
        for(const auto& target:condition.targets)bodies.push_back(index(target));
    }
    return result;
}
std::vector<FemElasticMaterial> fem_assembly_element_materials(
        const workspace::AssemblyFemSources& sources,std::span<const std::size_t> element_bodies) {
    std::vector<FemElasticMaterial> bodies,result;
    for(const auto& body:sources.bodies)bodies.push_back(fem_elastic_material(body.material));
    for(const auto& weld:sources.welds)bodies.push_back({weld.selection.young_MPa,weld.selection.poisson});
    result.reserve(element_bodies.size());
    for(const auto body:element_bodies) {
        if(body>=bodies.size())throw std::invalid_argument("The FEM generator returned an invalid mesh.");
        result.push_back(bodies[body]);
    }
    return result;
}
}
