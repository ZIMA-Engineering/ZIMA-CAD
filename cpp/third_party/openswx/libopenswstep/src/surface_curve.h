// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_SURFACE_CURVE_H_
#define OPENSWSTEP_SRC_SURFACE_CURVE_H_
#include "nurbs_patch.h"

namespace openswstep::internal {
// Finds the curve of a spline up to degree three, also a rational one, in the
// parameter space of an open B-surface: a cubic plane spline q with S(q(t))
// near C(t) for equal parameters t. The Bernstein coefficients of S(q(t)) -
// C(t) prove that the distance is at most `allowance` everywhere, not only at
// samples. Fails if the curve leaves the surface or its domain; it is not moved
// onto the surface. With `seam`, both U sides of the surface are the same
// curve. The course of the curve then decides on which one it starts.
[[nodiscard]] openparasolid::Result<openparasolid::NurbsCurveGeometry>
FitSurfaceCurve(const openparasolid::NurbsSurfaceGeometry& surface,
                const openparasolid::NurbsCurveGeometry& curve,
                double allowance, uint64_t& checks, bool seam = false);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_SURFACE_CURVE_H_
