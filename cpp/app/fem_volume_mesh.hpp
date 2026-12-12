#pragma once

#include "fem_progress.hpp"

#include <zima/document/fem_definition.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <array>

namespace zima::app {
struct FemMeshConditionRegion {
    document::FemRegionKind kind;
    std::vector<std::uint32_t> nodes;
    // Gmsh ordering for a point, a linear/quadratic line or triangle. Only
    // the first 1, 2/3 or 3/6 entries respectively belong to the element.
    std::vector<std::array<std::uint32_t,6>> elements;
    std::optional<kernel::SurfaceGeometry> cylinder;
    // Optional explicit material side for an Assembly interface. One owning
    // tetrahedron per surface element; an empty vector uses the ordinary
    // single-exterior-face lookup. Node sharing does not identify this side.
    std::vector<std::size_t> surface_owners;
};

struct FemVolumeMesh {
    kernel::ViewerMesh surface;
    std::vector<std::array<std::uint32_t,10>> tetrahedra;
    document::FemElementOrder order;
    std::map<std::string,FemMeshConditionRegion> condition_regions;
    // One owning tetrahedron per displayed exterior triangle, including
    // each subdivision of a quadratic face. Disposable calculation data.
    std::vector<std::size_t> surface_elements;
};

[[nodiscard]] FemVolumeMesh generate_fem_volume_mesh(
    const kernel::BodyResult& source,const document::FemDefinition& definition,
    const FemProgressCallback& progress = {});
}
