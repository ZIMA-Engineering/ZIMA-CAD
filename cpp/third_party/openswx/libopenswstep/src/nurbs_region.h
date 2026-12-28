// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_NURBS_REGION_H_
#define OPENSWSTEP_SRC_NURBS_REGION_H_
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "nurbs_patch.h"

namespace openswstep::internal {
struct NurbsRegion {
  // The surface and the enclosure of its volume integral.
  NurbsPatch patch;
  // The enclosing loop; absent for a band.
  std::optional<std::size_t> outer_loop = 0;
};
// Faces on B-surfaces inside one loop of any edges, with or without holes. The
// edges may be lines, circles, ellipses or splines up to degree three. Proves
// - with a parameter curve that every edge stays within a quarter of the
//   tolerance of the surface;
// - in the parameter plane that all loops are simple, separate, not nested and
//   run in the direction of the face normal;
// - that the surface is regular and does not intersect itself over the
//   parameter rectangle around the loops.
// The volume is enclosed by interval bounds on a grid, which is coarse: it only
// has to decide the orientation of a closed shell.
[[nodiscard]] openparasolid::Result<NurbsRegion> ValidateNurbsRegion(
    std::span<const std::vector<PlanarCurve>> loops,
    const openparasolid::NurbsSurfaceGeometry& surface, bool natural_sense,
    openparasolid::Vector3 volume_origin, double tolerance, uint64_t& checks);
// Faces on a closed B-surface, such as a coiled wire, between two loops that
// wind once around it in opposite directions. The band is cut along a parameter
// line and unrolled, so that both loops and both sides of the cut form a single
// loop with the proofs above. The surface must also be regular and free of
// intersections across the cut. It keeps its complete domain.
[[nodiscard]] openparasolid::Result<NurbsRegion> ValidateNurbsBand(
    std::span<const std::vector<PlanarCurve>> loops,
    const openparasolid::NurbsSurfaceGeometry& surface, bool natural_sense,
    openparasolid::Vector3 volume_origin, double tolerance, uint64_t& checks);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_NURBS_REGION_H_
