#pragma once
#include "fem_linear_statics.hpp"
#include <zima/workspace/assembly_fem_sources.hpp>

namespace zima::app {
[[nodiscard]] FemAssemblyMeshDefinition fem_assembly_mesh_definition(
    const assembly::FemStudy&,const workspace::AssemblyFemSources&);
[[nodiscard]] std::vector<FemElasticMaterial> fem_assembly_element_materials(
    const workspace::AssemblyFemSources&,std::span<const std::size_t> element_bodies);
}
