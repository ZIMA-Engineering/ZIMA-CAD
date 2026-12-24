#pragma once

#include "fem_progress.hpp"

#include <zima/document/fem_definition.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <zima/assembly/weld.hpp>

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
    // SIZE_MAX denotes an internal partition with no unique material side;
    // only a load with an explicit authored normal may use that surface.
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
    // Internal faces that were actually joined during assembly partitioning.
    struct WeldFace {std::array<std::uint32_t,3> nodes;std::array<std::size_t,2> cells;};
    std::vector<WeldFace> weld_faces;
};

[[nodiscard]] FemVolumeMesh generate_fem_volume_mesh(
    const kernel::BodyResult& source,const document::FemDefinition& definition,
    const FemProgressCallback& progress = {});

struct FemWeldInterface {
    std::size_t deposit,support;
    assembly::WeldStrip strip;
};
struct FemSpotInterface {
    std::array<std::size_t,2> supports;
    assembly::WeldSpot disc;
    std::optional<assembly::WeldPatch> patch;
};
struct FemAssemblyMeshDefinition {
    std::vector<std::array<std::size_t,2>> bonded_bodies;
    std::map<std::string,std::vector<std::size_t>> condition_bodies;
    std::vector<FemWeldInterface> weld_interfaces;
    std::vector<FemSpotInterface> spot_interfaces;
    // Private material regions of an inserted Part or weldment. The last
    // entry is empty only when a local addition owns the remaining solid.
    std::vector<std::string> stock_regions;
};
struct FemAssemblyVolumeMesh {
    FemVolumeMesh mesh;
    std::vector<std::size_t> element_bodies;
};
// source is a calculated compound whose ordered direct children are the
// selected, already placed material Bodies. Their exact references must carry
// complete occurrence paths. Original solids remain independent unless bonded.
[[nodiscard]] FemAssemblyVolumeMesh generate_fem_assembly_volume_mesh(
    const kernel::BodyResult& source,const document::FemDefinition& definition,
    const FemAssemblyMeshDefinition& domains,const FemProgressCallback& progress = {});
}
