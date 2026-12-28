#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>

namespace zima::kernel {
// Maxima at regular points of the exact common edge. The fraction is
// the normalized parameter along the underlying curve, not arc length.
struct SeamInspection {
    static constexpr int station_count=33;
    struct Maximum { double difference{},fraction{}; };
    // Incidence error (mm), normal angle (deg), normal curvature (1/mm)
    // and its first two derivatives by section arc length.
    std::array<Maximum,5> maxima;
};
[[nodiscard]] SeamInspection inspect_seam(const BodyResult&,const EdgeReference&);
}
