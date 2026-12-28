#pragma once
#include <zima/flow/wind_tunnel.hpp>
#include <functional>
#include <iosfwd>
#include <optional>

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
// Constant-section wing. All coordinates and circulation / speed are
// in mm here, in the same frame and units as the air tetrahedra.
struct WingWake {
    Vec3 quarter_mm,tail_mm;
    double span_mm{},area_m2{},cl{};
    std::vector<double> gamma_mm;
};
[[nodiscard]] WingWake wing_wake(const kernel::BodyResult&,double mm_per_unit,const TunnelSettings&);
struct WingLift {
    double area_m2{},circulation_cl{},pressure_cl{};
};
struct VolumeFlow {
    std::optional<WingLift> lift;
    // Piecewise constant world velocities for one m/s inlet speed.
    std::vector<Vec3> velocity;
    std::vector<AirSkin> skin,inlet;
    // Opposite vertex -> adjacent cell. A boundary has no neighbour.
    std::vector<Tetra> neighbours;
    double air_mm3{},material_mm3{},inlet_m2{},outlet_m2{},residual{},max_flux_error_mm2{};
    unsigned iterations{};
};
using Iteration=std::function<void(unsigned,double)>;
[[nodiscard]] VolumeFlow solve_air(const AirMesh&,const TunnelBox&,const Iteration& = {},
                                   const WingWake* wake=nullptr);
[[nodiscard]] double relative_pressure(Vec3 unit_velocity,double speed,double density);
void write_air_vtu(std::ostream&,const AirMesh&,const VolumeFlow&,double speed,double density);
struct PressureLoad {
    Vec3 force_n, moment_nm;
};
// Integrate on the outward boundary of the fluid. Moments use world axes.
[[nodiscard]] PressureLoad pressure_load(const AirMesh&,const VolumeFlow&,double speed,
                                         double density,Vec3 reference_mm);
struct AirPath {
    std::vector<Vec3> points_mm;
    std::vector<std::uint32_t> cells;
};
// Trace the computed cellwise constant velocity, stopping at exterior faces.
[[nodiscard]] std::vector<AirPath> streamlines(const AirMesh&,const VolumeFlow&,const TunnelBox&,unsigned count);
// Derived diagnostic data per 1 m/s inlet speed. Missing gradients are NaN.
struct RotationField {
    std::vector<Vec3> curl_s;      // per cell, multiply by inlet speed
    std::vector<double> node_q;    // per node, multiply by speed squared
};
[[nodiscard]] RotationField rotation_field(const AirMesh&,const VolumeFlow&);
struct AirSlice {
    std::vector<Vec3> vertices;
    std::vector<std::uint32_t> triangles,owners;
};
// Linear interpolation on the same tetrahedra as the solution.
[[nodiscard]] AirSlice isosurface(const AirMesh&,std::span<const double>,double threshold);
// Plane p dot normal = offset_mm, normal is a unit world direction.
[[nodiscard]] AirSlice cut_air(const AirMesh&,Vec3 normal,double offset_mm);
}
