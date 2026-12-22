#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <span>
#include <stdexcept>
#include <optional>

class TopoDS_Shape;
namespace zima::flow {
using kernel::Vec3;
// The right-handed tunnel frame has X downstream, Y up, Z across.
// Angles describe air velocity, first in XY, then towards +Z.
struct TunnelInlet {
    std::string sketch_id;
    Vec3 center_mm,normal,up;
    double height_mm{},width_mm{};
    bool circular{};
    bool operator==(const TunnelInlet&) const = default;
};
// The profile and frame come from the evaluated Sketch, never from display edges.
[[nodiscard]] TunnelInlet tunnel_inlet(const kernel::ProjectionRequest&,double mm_per_unit);
struct TunnelSettings {
    double azimuth_deg=5.,elevation_deg=0.;
    bool reverse=false;
    double inlet_mm=2000.,outlet_mm=4000.,side_mm=1000.,vertical_mm=1000.;
    std::optional<TunnelInlet> inlet;
    double length_mm{};
    // External source normal and up vector, resolved in document coordinates.
    std::optional<std::array<Vec3,2>> orientation;
    // A placed inlet overrides the automatic upstream clearance. A study
    // rectangle can cut through the obstacle at the lateral slip walls.
    std::optional<Vec3> source_mm;
    std::optional<TunnelInlet> window;
    bool operator==(const TunnelSettings&) const = default;
};
struct TunnelBox {
    Vec3 x,y,z;
    Vec3 low,high; // Local coordinates in mm
    bool circular{};
    bool clipped{};
    Vec3 inlet_center() const { return world({low.x,(low.y+high.y)*.5,(low.z+high.z)*.5}); }
    Vec3 local(Vec3 world_mm) const;
    Vec3 world(Vec3 local_mm) const;
    double volume_mm3() const;
};
struct InvalidSourcePlane : std::invalid_argument {
    InvalidSourcePlane():std::invalid_argument("Inlet must be upstream of the body"){}
};
struct TunnelShape;
[[nodiscard]] TunnelBox tunnel_envelope(const kernel::BodyResult&,double mm_per_unit,const TunnelSettings&);
struct TunnelDomain {
    TunnelBox box;
    double air_mm3,material_mm3;
    std::shared_ptr<const TunnelShape> shape;
    Vec3 obstacle_low,obstacle_high;
};
// Approximate, for immediate display only. Never used as the calculation input.
[[nodiscard]] TunnelBox preview_tunnel(std::span<const Vec3>,double mm_per_unit,const TunnelSettings&);
[[nodiscard]] TunnelDomain calculate_tunnel(const kernel::BodyResult&,double mm_per_unit,const TunnelSettings&);
[[nodiscard]] const TopoDS_Shape& tunnel_air_shape(const TunnelDomain&);
[[nodiscard]] std::string tunnel_step(const TunnelDomain&);
}
