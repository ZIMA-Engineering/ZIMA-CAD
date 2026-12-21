#pragma once

#include <vector>

namespace zima::flow {

// Meridional section of a horizontal, round tube. SI units at the interface.
// x is the fractional length, eta the fractional radius at x, both in [0,1].
struct OperatingPoint {
    double diameter_m{.1}, inlet_m_s{2.}, density_kg_m3{1000.};
};

struct Sample {
    double axial_m_s{}, radial_m_s{}, speed_m_s{}, pressure_change_Pa{}, flux_fraction{};
};

class Venturi {
public:
    // Only the diameter ratio determines the normalized potential flow.
    explicit Venturi(double throat_ratio, unsigned resolution = 24);
    static constexpr double length_in_radii = 20.;
    static constexpr double throat = 8. / length_in_radii;
    double radius_ratio(double x) const;
    double volume_m3_s(OperatingPoint op) const;
    double mean_speed(double x, OperatingPoint op) const;
    Sample sample(double x, double eta, OperatingPoint op) const;
    double streamline(double x, double flux_fraction) const;

private:
    struct Field { double f, dx, dr; };
    Field field(double x, double eta) const;
    double slope(double x) const;
    double ratio_;
    unsigned n_;
    std::vector<double> field_;
};

} // namespace zima::flow
