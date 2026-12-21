#pragma once
#include <zima/flow/airfoil.hpp>
#include <zima/sketcher/sketch.hpp>

namespace zima::flow {
sketcher::CurveEquation naca0012();
Airfoil sketch_airfoil(const sketcher::Sketch&,double mm_per_unit,int panels_per_side=96);
Airfoil section_airfoil(std::vector<kernel::BSplineGeometry>,double mm_per_unit,int panels_per_side=96);
} // namespace zima::flow
