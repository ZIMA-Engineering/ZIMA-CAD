// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_IMPLICIT_SECTION_H_
#define OPENSWSTEP_SRC_IMPLICIT_SECTION_H_
#include "intersection_circle.h"
namespace openswstep::internal {
// Plane sections of regular cones and ring tori, including recognized spun
// tori. Source charts select the branch; they are not exported as polylines.
bool IsImplicitPlaneSection(const openparasolid::Model& model,
                            const openparasolid::GeometryObject& curve);
[[nodiscard]] openparasolid::Result<IntersectionCurveRecovery>
RecoverImplicitPlaneSection(
    const openparasolid::Model& model,
    const openparasolid::GeometryObject& curve,
    std::span<const openparasolid::BoundFinGeometry* const> uses,
    double tolerance, uint64_t& checks);
// Transversal intersections of two PLANE/CYLINDER/CONE/SPHERE/ring TORUS
// supports, at least one of them curved. The result is a cubic B-spline. An
// interval Newton test in a tube around every span proves that the tube holds
// exactly one intersection point per cross-section; the tube's half diagonal is
// below half the tolerance. Complete vertex-free rings are supported.
bool IsImplicitIntersection(const openparasolid::Model& model,
                            const openparasolid::GeometryObject& curve);
[[nodiscard]] openparasolid::Result<IntersectionCurveRecovery>
RecoverImplicitIntersection(
    const openparasolid::Model& model,
    const openparasolid::GeometryObject& curve,
    std::span<const openparasolid::BoundFinGeometry* const> uses,
    double tolerance, uint64_t& checks);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_IMPLICIT_SECTION_H_
