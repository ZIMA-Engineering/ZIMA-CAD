// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_ANALYTIC_PATCH_H_
#define OPENSWSTEP_SRC_ANALYTIC_PATCH_H_
#include <cstddef>
#include <optional>
#include <vector>

#include "convex_boundary.h"
#include "spun_ellipse.h"
#include "sweep_bounds.h"
namespace openswstep::internal {
struct AnalyticPatch {
  // Oriented boundary integral of (p-origin).n dA, multiplied by six/three.
  sweep_bounds::Interval volume6;
  openparasolid::Vector3 origin;
};
// One simple contractible loop in an injective regular cylinder/cone/torus
// parameter chart. Bernstein hulls enclose source curves; interval inverses
// certify simplicity and interval boundary integration bounds signed volume.
[[nodiscard]] openparasolid::Result<AnalyticPatch> ValidateAnalyticPatch(
    std::span<const PlanarCurve> curves,
    const openparasolid::GeometryPayload& surface, bool natural_sense,
    openparasolid::Vector3 volume_origin, double tolerance, uint64_t& checks);
struct AnalyticRegion {
  AnalyticPatch patch;
  // The enclosing loop; absent for a band between two loops around the axis.
  std::optional<std::size_t> outer_loop;
};
// A connected region with any number of holes in the same charts: either inside
// one contractible loop, or between two loops that wind once around the axis, or
// between two loops that wind once around the tube of a ring. A given elliptic
// ring replaces the surface. All loops are simple and separated, also from their
// periodic copies. Bands of rings have no holes.
// Crossing parity on the certified boxes proves how they are nested.
[[nodiscard]] openparasolid::Result<AnalyticRegion> ValidateAnalyticRegion(
    std::span<const std::vector<PlanarCurve>> loops,
    const openparasolid::GeometryPayload& surface, bool natural_sense,
    openparasolid::Vector3 volume_origin, double tolerance, uint64_t& checks,
    const EllipticRing* ring = nullptr);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_ANALYTIC_PATCH_H_
