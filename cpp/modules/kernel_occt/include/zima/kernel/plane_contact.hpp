#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <functional>

namespace zima::kernel {
// Returns an empty projector for missing, ambiguous or non-planar topology.
struct PlaneContact {
    std::function<Vec3(Vec3)> nearest;
    std::function<double(Vec3,Vec3)> travel_fraction;
};
[[nodiscard]] PlaneContact plane_contact(const BodySnapshot&,const FaceReference&);
}
