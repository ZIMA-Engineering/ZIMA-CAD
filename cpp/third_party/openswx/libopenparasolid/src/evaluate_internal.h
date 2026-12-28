// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENPARASOLID_SRC_EVALUATE_INTERNAL_H_
#define OPENPARASOLID_SRC_EVALUATE_INTERNAL_H_

#include <array>
#include <optional>

#include "openparasolid/evaluate.h"

namespace openparasolid::internal {
[[nodiscard]] std::optional<ParseError> ValidateIntersectionOptions(
    const IntersectionEvaluationOptions& options);
// Evaluates with a chart that EvaluateIntersectionChart returned for the same
// curve and options. The caller has validated the parameter and the options.
[[nodiscard]] Result<IntersectionCurveEvaluation> EvaluatePreparedIntersection(
    const Model& model, NodeId curve, const IntersectionChartEvaluation& chart,
    double parameter, const IntersectionEvaluationOptions& options);
// Validates axis/controls and reads the actual expanded-knot domain.
[[nodiscard]] Result<std::array<double, 2>> NurbsCurveDomain(
    const NurbsCurveGeometry& curve);
// Certifies a positive projected derivative, using derivative control signs or
// outward-rounded local blossom extraction and bounded Bernstein subdivision
// on every original knot span (up to degree seven). Rational curves certify
// the positive A'W-AW' numerator, with arbitrary valid interior multiplicities.
[[nodiscard]] Result<bool> CertifyMonotoneNurbsProjection(
    const NurbsCurveGeometry& curve, std::array<long double, 3> direction);
// Rational curves require degree <= 7 and a positive Bernstein numerator
// A'W-AW' on every span, within a fixed work budget.
// Recovers one parameter of an open, clamped 3D curve only when
// its endpoint-chord projection has a certified strictly positive derivative.
// Bounded bisection preserves original knot units and verifies 3D membership.
[[nodiscard]] Result<double> InvertMonotoneNurbsCurve(
    const NurbsCurveGeometry& curve, Vector3 point, double tolerance);
// Bounds are u-low, u-high, v-low, v-high; validates before extracting knots.
[[nodiscard]] Result<std::array<double, 4>> NurbsSurfaceDomain(
    const NurbsSurfaceGeometry& surface);
[[nodiscard]] Result<SurfaceParameters> InvertNurbsSurface(
    const NurbsSurfaceGeometry& surface, Vector3 point, double tolerance,
    std::optional<SurfaceParameterSeed> seed);
[[nodiscard]] Result<Vector3> UnitCrossProduct(Vector3 first, Vector3 second,
                                              bool reverse);
[[nodiscard]] Result<Vector3> UnitSurfaceNormal(
    const SurfaceEvaluation& sample, bool reverse);
// Applies all offsets to an analytic basis. A B-surface has no exact offset of
// its own kind, and blends depend on the model: if `remaining` is given, such a
// basis itself is returned together with the sum of the distances along its
// natural normal. `basis` receives the node of the basis.
[[nodiscard]] Result<GeometryPayload> ResolveOffsetSurface(
    const Model& model, NodeId surface,
    std::optional<SurfaceParameterSeed> parameters = std::nullopt,
    double* remaining = nullptr, NodeId* basis = nullptr);
// Moves an analytic surface along its natural normal.
[[nodiscard]] std::optional<ParseError> ShiftAnalyticSurface(
    GeometryPayload& surface, double distance);
struct SurfaceCurvature {
  SurfaceEvaluation first;
  Vector3 uu, uv, vv;  // second derivatives
};
// Beyond the domain the surface continues as a straight line along the
// derivative at the end; intersection charts of transmitted models agree with
// this to the last digit, unlike with the polynomial of the end piece.
[[nodiscard]] Result<SurfaceCurvature> EvaluateNurbsCurvature(
    const NurbsSurfaceGeometry& surface, double u, double v);
// Like EvaluateSurface, but a B-surface continues beyond its domain. Curves in
// the parameter space of a surface can leave it within the edge tolerance.
[[nodiscard]] Result<SurfaceEvaluation> EvaluateSurfaceBeyond(
    const Model& model, NodeId surface, double u, double v);
// The point of a B-surface moved along its natural normal, with exact partials.
// XT allows out-of-range evaluations: spines of blends run beyond the surface.
[[nodiscard]] Result<SurfaceEvaluation> EvaluateNurbsOffset(
    const NurbsSurfaceGeometry& surface, double distance, double u, double v);
// Finds a foot point by a grid of starting points on every knot span and damped
// Gauss-Newton steps, or from the seed alone if possible. It may lie up to four
// lengths of the domain beyond the ends of an axis that is not closed.
[[nodiscard]] Result<SurfaceParameters> InvertNurbsOffset(
    const NurbsSurfaceGeometry& surface, double distance, Vector3 point,
    double tolerance, std::optional<SurfaceParameterSeed> seed);
// The surface parallel to a blend at a distance along its natural normal has
// the same spine and another radius. Boundaries of blends have no offsets.
[[nodiscard]] Result<SurfaceEvaluation> EvaluateBlend(const Model& model,
                                                      NodeId surface, double u,
                                                      double v,
                                                      double distance = 0);
[[nodiscard]] Result<SurfaceParameters> InvertBlend(
    const Model& model, NodeId surface, Vector3 point, double tolerance,
    std::optional<SurfaceParameterSeed> seed = std::nullopt,
    double distance = 0);
[[nodiscard]] Result<SurfaceParameters> InvertSweptSurface(
    const Model& model, NodeId surface, Vector3 point, double tolerance,
    std::optional<SurfaceParameterSeed> seed = std::nullopt);
[[nodiscard]] Result<SurfaceParameters> InvertSpunSurface(
    const Model& model, NodeId surface, Vector3 point, double tolerance,
    std::optional<SurfaceParameterSeed> seed = std::nullopt);
[[nodiscard]] Result<SurfaceParameters> InvertOffsetSurface(
    const Model& model, NodeId surface, Vector3 point, double tolerance,
    std::optional<SurfaceParameterSeed> seed = std::nullopt);
[[nodiscard]] Result<SurfaceEvaluation> EvaluateOffsetSurface(
    const Model& model, NodeId surface, double u, double v);
// The public dispatchers validate that all parameters are finite.
[[nodiscard]] Result<CurveEvaluation> EvaluateNurbsCurve(
    const NurbsCurveGeometry& curve, double parameter);
[[nodiscard]] Result<SurfaceEvaluation> EvaluateNurbsSurface(
    const NurbsSurfaceGeometry& surface, double u, double v);
[[nodiscard]] Result<SurfaceEvaluation> EvaluateSpunProfile(
    const SpunSurfaceGeometry& surface, const CurveEvaluation& profile,
    double v);
[[nodiscard]] Result<SurfaceEvaluation> EvaluateSweptSection(
    const SweptSurfaceGeometry& surface, const CurveEvaluation& section,
    double v);
}  // namespace openparasolid::internal

#endif  // OPENPARASOLID_SRC_EVALUATE_INTERNAL_H_
