// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_BLEND_SURFACE_H_
#define OPENSWSTEP_SRC_BLEND_SURFACE_H_
#include <array>
#include <span>

#include "convex_boundary.h"

namespace openswstep::internal {
// Builds a rolling ball blend with the spine parameters range[0]..range[1] as a
// B-surface with the same U. Every section at a knot is the exact arc between
// the contact points, V from 0 to 1; between the knots, a cubic interpolates
// the arcs and their derivatives. Knots are added until samples inside every
// span are within an eighth of `allowance` of the blend. dS/du x dS/dv has the
// same direction as for the blend.
[[nodiscard]] openparasolid::Result<openparasolid::NurbsSurfaceGeometry>
FitBlendSurface(const openparasolid::Model& model, openparasolid::NodeId blend,
                std::array<double, 2> range, double allowance,
                uint64_t& checks);
// The B-surface of a blend that covers a face with the given boundary curves.
// They only have to be near the blend; the check of the face proves the rest.
[[nodiscard]] openparasolid::Result<openparasolid::NurbsSurfaceGeometry>
FitBlendFace(const openparasolid::Model& model, openparasolid::NodeId blend,
             std::span<const PlanarCurve> boundary, double tolerance,
             uint64_t& checks);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_BLEND_SURFACE_H_
