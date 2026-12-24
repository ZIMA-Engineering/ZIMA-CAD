#pragma once
#include "fem_volume_mesh.hpp"

namespace zima::app {
struct FemMeshDomains {
    // Original connected solid-region ownership, before private meshing splits.
    // Different regions in the same authored Body remain mechanically separate.
    std::optional<std::size_t> local_material;
    std::vector<std::size_t> element_regions;
    std::vector<std::size_t> region_bodies;
    std::vector<std::array<std::size_t,2>> bonded_bodies;
    std::map<std::string,std::vector<std::size_t>> condition_bodies;
    std::vector<FemWeldInterface> weld_interfaces;
    // Sorted corner nodes of exact fragmented disc faces and their expected
    // two source Bodies. Quadratic midside nodes follow the owning cells.
    std::map<std::array<std::uint32_t,3>,std::array<std::size_t,2>> spot_faces;
};

// Input is a conforming mesh of non-overlapping exact native source volumes.
// Coincident interface nodes become independent degrees of freedom unless an
// explicit Body pair bonds their common surface. No coordinate-nearest matching.
[[nodiscard]] FemVolumeMesh partition_fem_mesh_domains(const FemVolumeMesh&,const FemMeshDomains&);
}
