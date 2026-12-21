#pragma once
#include "fem_volume_mesh.hpp"
class TopoDS_Shape;
namespace zima::app {
// Private T4 volume only. No FEM condition or displayed boundary reconstruction.
[[nodiscard]] FemVolumeMesh graded_volume_mesh(const TopoDS_Shape&,double minimum_mm,double maximum_mm,
    const std::function<double(kernel::Vec3)>&,const FemProgressCallback&);
}
