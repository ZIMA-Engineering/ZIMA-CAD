#pragma once
#include "fem_linear_statics.hpp"
#include <zima/flow/airfoil.hpp>

namespace zima::app {
// Local XY is the CFD section, Z runs from the fixed root to the free tip.
// The temporary calculation owns no document or CAD face references.
struct AirfoilFemResult {
    FemStaticResult solution;
    std::vector<kernel::Vec3> nodes_mm,loads_N;
    std::vector<std::array<std::uint32_t,10>> tetrahedra;
    unsigned nodes_per_section{};
    kernel::Vec3 force_N{},moment_Nm{},reaction_N{},reaction_moment_Nm{};
};

[[nodiscard]] AirfoilFemResult solve_airfoil_fem(const flow::AirfoilResult&,double density,double speed,
    double span_mm,FemElasticMaterial,unsigned span_steps,unsigned half_layers,const FemProgressCallback& = {});
}
