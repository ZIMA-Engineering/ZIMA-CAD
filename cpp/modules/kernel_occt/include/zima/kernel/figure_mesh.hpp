#pragma once
#include <zima/kernel/figure_display.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <span>

class gp_Trsf;

namespace zima::kernel::figure {
// A standard OCCT archive of polygon-only faces. It is the display mesh
// of the embedded rig, never a solid, surface support or source of mates.
inline bool visual(const StepRequest& step) {
    return step.source_path.starts_with(glbPrefix) && step.topology.empty();
}
std::shared_ptr<const std::string> freeze(std::span<const Vec3> vertices,
    std::span<const std::uint32_t> indices, std::span<const std::size_t> counts);
ViewerMesh display(const StepRequest& step, const std::string& owner, const gp_Trsf& placement);
}
