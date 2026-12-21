#pragma once
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::kernel {
// Explicit section calculation on an already published body. Return one closed
// loop of trimmed curves in section XY. Reject open, branched or multiple wires.
std::vector<BSplineGeometry> planar_profile(const BodyResult&, Vec3 origin,
                                            Vec3 horizontal, Vec3 vertical, Vec3 normal);
} // namespace zima::kernel
