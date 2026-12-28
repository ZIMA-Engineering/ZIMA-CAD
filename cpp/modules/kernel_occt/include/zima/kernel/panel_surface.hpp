#pragma once
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::kernel {
// Materialize only the selected trimmed face of a saved calculation, on OK.
[[nodiscard]] std::shared_ptr<const ExactSurfaceGeometry> resolve_panel_surface(
    const BodyResult&,const FaceReference&);
}
