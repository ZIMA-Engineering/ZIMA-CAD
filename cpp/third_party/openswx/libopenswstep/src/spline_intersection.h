// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_SPLINE_INTERSECTION_H_
#define OPENSWSTEP_SRC_SPLINE_INTERSECTION_H_
#include <vector>

#include "intersection_circle.h"
namespace openswstep::internal {
// Edges along a knot line of a B-surface whose own curve has no STEP type.
// Lofts between two cylinders overlap them a little; the knot line marks the
// original border. It lies exactly on the B-surface and passes the vertices.
// Handles
// - intersections with a cylinder: the line is proven to have a distance below
//   the tolerance from it and passes all chart points of the edge in order;
// - curves in the parameter space of the other surface, such as a helix: the
//   line is proven to follow it within the tolerance.
// Other edges are left out of the result; nothing is fitted.
[[nodiscard]] openparasolid::Result<std::vector<IntersectionCurveRecovery>>
RecoverSplineIntersections(const openparasolid::Model& model,
                           const openparasolid::BodyGeometryBinding& body,
                           double tolerance, uint64_t& remaining_checks);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_SPLINE_INTERSECTION_H_
