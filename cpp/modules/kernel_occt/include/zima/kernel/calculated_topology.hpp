// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <TopoDS_Shape.hxx>

namespace zima::kernel {
// Materialized for a single explicit analysis. Preserve every native alias.
struct CalculatedTopology {
    TopoDS_Shape shape;
    std::vector<std::pair<TopoDS_Shape,FaceReference>> faces;
    std::vector<std::pair<TopoDS_Shape,EdgeReference>> edges;
    std::vector<std::pair<TopoDS_Shape,VertexReference>> vertices;
};
[[nodiscard]] CalculatedTopology calculated_topology(const BodyResult&);
}
