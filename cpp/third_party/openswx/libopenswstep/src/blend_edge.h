// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_BLEND_EDGE_H_
#define OPENSWSTEP_SRC_BLEND_EDGE_H_
#include <set>
#include <vector>

#include "intersection_circle.h"

namespace openswstep::internal {
// Edges of rolling ball blends and other intersections of a B-surface with an
// analytic surface. The curve is a cubic spline through points of the source
// intersection. The distance between the points is only sampled here; the
// checks of both faces must prove that the curve stays on their surfaces. Other
// edges and `skipped_edges` are left out of the result.
[[nodiscard]] openparasolid::Result<std::vector<IntersectionCurveRecovery>>
RecoverBlendEdges(const openparasolid::Model& model,
                  const openparasolid::BodyGeometryBinding& body,
                  double tolerance, uint64_t& remaining_checks,
                  const std::set<uint32_t>& skipped_edges);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_BLEND_EDGE_H_
