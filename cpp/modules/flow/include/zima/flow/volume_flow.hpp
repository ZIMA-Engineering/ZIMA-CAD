#pragma once
#include <zima/flow/wind_tunnel.hpp>
#include <functional>
#include <iosfwd>

namespace zima::flow {
using Tetra=std::array<std::uint32_t,4>;
using AirFace=std::array<std::uint32_t,3>;
struct AirMesh {
    std::vector<Vec3> nodes_mm;
    std::vector<Tetra> cells;
};
struct AirSkin {
    AirFace nodes;
    std::uint32_t cell;
};
struct VolumeFlow {
    // Piecewise constant world velocities for one m/s inlet speed.
    std::vector<Vec3> velocity;
    std::vector<AirSkin> skin;
    double air_mm3{},inlet_m2{},outlet_m2{},residual{},max_flux_error_mm2{};
    unsigned iterations{};
};
using Iteration=std::function<void(unsigned,double)>;
[[nodiscard]] VolumeFlow solve_air(const AirMesh&,const TunnelBox&,const Iteration& = {});
[[nodiscard]] double relative_pressure(Vec3 unit_velocity,double speed,double density);
void write_air_vtu(std::ostream&,const AirMesh&,const VolumeFlow&,double speed,double density);
struct AirSlice {
    std::vector<Vec3> vertices;
    std::vector<std::uint32_t> triangles,owners;
};
// Plane p dot normal = offset_mm, normal is a unit world direction.
[[nodiscard]] AirSlice cut_air(const AirMesh&,Vec3 normal,double offset_mm);
}
