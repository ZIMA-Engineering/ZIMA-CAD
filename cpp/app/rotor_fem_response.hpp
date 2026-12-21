#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <cmath>
#include <vector>

namespace zima::app {
// For a fixed linear elastic problem with a single pressure load, displacement
// and reactions are linear. Peaks of norms and equivalent stress are unsigned.
struct RotorFemResponse {
    double displacement_mm{}, stress_MPa{}, reaction_N{}; // response at 1 MPa
    struct Triangle { std::array<kernel::Vec3,3> points; double stress_MPa; };
    std::vector<Triangle> front;
    std::size_t elements{};
    double peak_stress(double pressure) const {return stress_MPa*std::abs(pressure);}
    double peak_displacement_um(double pressure) const {return displacement_mm*1000.*std::abs(pressure);}
    double signed_reaction(double pressure) const {return reaction_N*pressure;}
};

}
