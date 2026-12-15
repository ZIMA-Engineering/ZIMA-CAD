#pragma once
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::document { struct ConstructionReference; }
namespace zima::assembly {
class AssemblyDocument;
// Finish an unmodified build_scene() packet after reading its annotations.
void prepare_drawing_scene(const AssemblyDocument&,kernel::ViewerMesh&);
// Convert a current build_scene() reference packet from persisted leaf-local
// supporting surfaces to the Assembly frame. Points, curves, topology and
// occurrence identity remain unchanged. The caller owns input validity.
[[nodiscard]] kernel::ViewerReferenceGeometry scene_reference_geometry(
    const AssemblyDocument&,kernel::ViewerReferenceGeometry);
// Select authored component supports before the ordinary occurrence/surface
// frame conversion. Local annotations are retained. The caller must collect
// every support consumed by its operation; this is not a displayed scene.
[[nodiscard]] kernel::ViewerReferenceGeometry selected_scene_reference_geometry(
    const AssemblyDocument&,const std::vector<document::ConstructionReference>&);
}
