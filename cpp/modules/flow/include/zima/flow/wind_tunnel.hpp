#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <span>

class TopoDS_Shape;
namespace zima::flow {
using kernel::Vec3;
// The right-handed tunnel frame has X downstream, Y up, Z across.
// Angles describe air velocity, first in XY, then towards +Z.
struct TunnelSettings {
    double azimuth_deg=5.,elevation_deg=0.;
    bool reverse=false;
    double inlet_mm=2000.,outlet_mm=4000.,side_mm=1000.,vertical_mm=1000.;
    bool operator==(const TunnelSettings&) const = default;
};
struct TunnelBox {
    Vec3 x,y,z;
    Vec3 low,high; // Local coordinates in mm
    Vec3 local(Vec3 world_mm) const;
    Vec3 world(Vec3 local_mm) const;
    double volume_mm3() const;
};
struct TunnelShape;
struct TunnelDomain {
    TunnelBox box;
    double air_mm3,material_mm3;
    std::shared_ptr<const TunnelShape> shape;
};
// Approximate, for immediate display only. Never used as the calculation input.
[[nodiscard]] TunnelBox preview_tunnel(std::span<const Vec3>,double mm_per_unit,const TunnelSettings&);
[[nodiscard]] TunnelDomain calculate_tunnel(const kernel::BodyResult&,double mm_per_unit,const TunnelSettings&);
[[nodiscard]] const TopoDS_Shape& tunnel_air_shape(const TunnelDomain&);
[[nodiscard]] std::string tunnel_step(const TunnelDomain&);
}
