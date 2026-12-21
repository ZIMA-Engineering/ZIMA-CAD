#pragma once
#include <zima/flow/airfoil.hpp>

namespace zima::flow {

// Classical lifting line for a straight, untwisted wing with the same
// section along the span. Chord on the supplied section is the root chord.
enum class Planform { Rectangular, Elliptic };
struct WingStation {
    double lift_per_m_N{},induced_angle_rad{};
};

class FiniteWing {
public:
    FiniteWing(const PanelFlow&,double full_span_m,Planform,double incidence_deg,unsigned modes=24);
    [[nodiscard]] double area_m2() const { return area_; }
    [[nodiscard]] double lift_coefficient() const { return cl_; }
    [[nodiscard]] double induced_drag_coefficient() const { return cdi_; }
    // Signed distance from the centreline. The tip angle is the limiting
    // value of the truncated series. Lift is zero at both tips.
    [[nodiscard]] WingStation at(double span_coordinate_m,double density,double speed) const;
private:
    double span_,area_,cl_{},cdi_{};
    std::vector<double> odd_;
};
} // namespace zima::flow
