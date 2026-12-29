#pragma once
#include <zima/kernel/occt_planar_edge_chamfer.hpp>
#include <optional>

namespace zima::kernel {
[[nodiscard]] bool is_blend_path_support(const TopoDS_Face&);
[[nodiscard]] std::optional<OcctPlanarEdgeChamferResult> blend_path_chamfer(
    const TopoDS_Shape&,std::span<const OcctPlanarEdgeChamferSelection>,
    OcctPlanarEdgeChamferMode,double,double,double,std::span<const OcctPlanarEdgeEndFaces>);
}
