#pragma once
#include <zima/sketcher/sketch.hpp>

namespace zima::sketcher {
[[nodiscard]] kernel::BSplineGeometry equation_geometry(const CurveEquation&);
[[nodiscard]] bool matches_equation(const Sketch&,const SketchBSpline&);
std::string set_equation(Sketch&,const std::string& spline_id,const CurveEquation&);
// Only an active T at this endpoint owns its direction. Incidence alone
// still permits a manually authored interpolation tangent.
[[nodiscard]] bool has_circular_spline_tangent(
    const Sketch&,const std::string& spline_id,const std::string& point_id);
void set_spline_handle(Sketch&,const std::string& spline_id,const std::string& point_id,
    const std::optional<std::array<double,2>>& handle);
}
