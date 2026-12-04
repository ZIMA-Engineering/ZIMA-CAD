#pragma once
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::assembly {
class AssemblyDocument;
// Convert a current build_scene() reference packet from persisted leaf-local
// supporting surfaces to the Assembly frame. Points, curves, topology and
// occurrence identity remain unchanged. The caller owns input validity.
[[nodiscard]] kernel::ViewerReferenceGeometry scene_reference_geometry(
    const AssemblyDocument&,kernel::ViewerReferenceGeometry);
}
