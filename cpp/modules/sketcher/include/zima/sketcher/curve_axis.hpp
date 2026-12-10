#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <optional>

namespace zima::sketcher {
struct CurveAxis {
    kernel::Vec3 point, direction;
    bool circular{};
    double radius{};
};
// Certify the exact native control geometry. Circular curves yield their
// centre/normal; collinear curves yield their supporting line. No display fit.
[[nodiscard]] std::optional<CurveAxis> certified_curve_axis(
    const kernel::BSplineGeometry& curve, double linear_tolerance);
}
