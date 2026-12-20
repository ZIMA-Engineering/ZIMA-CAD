#pragma once
#include <zima/sketcher/sketch.hpp>

namespace zima::sketcher {
[[nodiscard]] kernel::BSplineGeometry equation_geometry(const CurveEquation&);
std::string set_equation(Sketch&,const std::string& spline_id,const CurveEquation&);
void set_spline_handle(Sketch&,const std::string& spline_id,const std::string& point_id,
    const std::optional<std::array<double,2>>& handle);
}
