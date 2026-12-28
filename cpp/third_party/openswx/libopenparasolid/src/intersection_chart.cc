// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <optional>
#include <utility>

#include "evaluate_internal.h"

namespace openparasolid {
namespace {
ParseError Invalid(const char* message) {
  return {ErrorCode::kInvalidRecord, 0, message};
}
Result<const GeometryObject*> InvertibleSurface(const Model& model, NodeId id) {
  const auto* node = model.FindNode(id);
  if (!node)
    return Result<const GeometryObject*>::Err(
        Invalid("Intersection chart surface target is missing"));
  switch (node->node_type) {
    case 50:
    case 51:
    case 52:
    case 53:
    case 54:
    case 56:
    case 59:
    case 60:
    case 67:
    case 68:
    case 124:
      break;
    case 120:
    case 201:
      return Result<const GeometryObject*>::Err(
          {ErrorCode::kUnsupportedFormat, node->source_offset,
           "Intersection chart requires supported surface inversion"});
    default:
      return Result<const GeometryObject*>::Err(
          Invalid("Intersection chart target is not a surface"));
  }
  if (!node->geometry)
    return Result<const GeometryObject*>::Err(
        {ErrorCode::kUnsupportedFormat, node->source_offset,
         "Intersection chart surface has no typed payload"});
  const auto* geometry = &model.geometry()[*node->geometry];
  if (!geometry->sense || (*geometry->sense != '+' && *geometry->sense != '-'))
    return Result<const GeometryObject*>::Err(
        {ErrorCode::kUnsupportedFormat, node->source_offset,
         "Intersection chart surface sense is unknown"});
  return Result<const GeometryObject*>::Ok(geometry);
}
ParseError AtPoint(ParseError error, std::size_t point, std::size_t surface) {
  error.message = "Intersection chart point " + std::to_string(point) +
                  ", surface " + std::to_string(surface) + ": " + error.message;
  return error;
}
using Vector = std::array<long double, 3>;
long double Dot(const Vector& a, const Vector& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vector Read(Vector3 p) { return {p.x, p.y, p.z}; }
Vector Chord(Vector3 from, Vector3 to) {
  return {static_cast<long double>(to.x) - from.x,
          static_cast<long double>(to.y) - from.y,
          static_cast<long double>(to.z) - from.z};
}
// Reads a limit of the type T. The curve must reach it in the direction of the
// chart and the first plane must be defined.
std::optional<IntersectionTerminator> FindTerminator(
    const Model& model, const IntersectionCurveGeometry& curve,
    const IntersectionChartEvaluation& chart, bool at_end, double tolerance) {
  const auto& limit = at_end ? curve.end : curve.start;
  if (limit.type != 'T' || limit.positions.size() != 2) return std::nullopt;
  const auto& points = curve.chart.positions;
  const auto& branch = at_end ? points.back() : points.front();
  const auto offset = Chord(limit.positions[1], branch);
  if (std::hypot(offset[0], offset[1], offset[2]) > tolerance)
    return std::nullopt;
  IntersectionTerminator out;
  out.position = limit.positions[0];
  // Both chords and the tangent run in the direction of the parameter.
  auto chord = at_end ? Chord(branch, out.position)
                      : Chord(out.position, branch);
  auto inner = at_end ? Chord(points[points.size() - 2], branch)
                      : Chord(branch, points[1]);
  const auto length = std::hypot(chord[0], chord[1], chord[2]),
             inner_length = std::hypot(inner[0], inner[1], inner[2]);
  if (!std::isfinite(length) || !(length > 0) || !(inner_length > 0))
    return std::nullopt;
  for (auto& x : chord) x /= length;
  for (auto& x : inner) x /= inner_length;
  const auto tangent = Read(at_end ? chart.tangents.back()
                                   : chart.tangents.front());
  const auto outward = Dot(tangent, chord), inward = Dot(tangent, inner);
  if (!(outward > 0) || !(inward > 0)) return std::nullopt;
  const auto& parameters = chart.parameterization.parameters;
  // The format does not define this step. Stored trims that end in a terminator
  // agree with the plain length of the chord, at a base scale of one; the
  // scale of the last chord would be off by some 1e-3 of the step.
  const long double step = length * curve.chart.base_scale;
  out.parameter = static_cast<double>(at_end ? parameters.back() + step
                                             : parameters.front() - step);
  if (!std::isfinite(out.parameter) ||
      out.parameter == (at_end ? parameters.back() : parameters.front()))
    return std::nullopt;
  // The normals of both surfaces at the singular point.
  std::array<std::optional<Vector3>, 2> normals;
  std::array<SurfaceParameters, 2> parameters_at{};
  const auto& branch_uv = at_end ? chart.surface_parameters.back()
                                 : chart.surface_parameters.front();
  for (std::size_t side = 0; side < 2; ++side) {
    parameters_at[side] = branch_uv[side];
    const auto uv = InvertSurface(
        model, curve.surfaces[side], out.position, tolerance,
        SurfaceParameterSeed{branch_uv[side].u, branch_uv[side].v});
    if (!uv.ok()) continue;
    const auto normal = EvaluateSurfaceNormal(model, curve.surfaces[side],
                                              uv.value().u, uv.value().v);
    if (!normal.ok()) continue;
    parameters_at[side] = uv.value();
    normals[side] = normal.value();
  }
  const auto* first = model.FindNode(curve.surfaces[0]);
  constexpr uint8_t kSecond = 'S';
  if ((first && first->node_type == 59) || limit.term_use == kSecond ||
      (!normals[0] && normals[1]))
    out.surface = 1;
  out.surface_parameters = parameters_at[out.surface];
  auto direction = normals[out.surface] ? Read(*normals[out.surface]) : tangent;
  const auto along = Dot(direction, chord);
  for (std::size_t i = 0; i < 3; ++i) direction[i] -= along * chord[i];
  const auto size = std::hypot(direction[0], direction[1], direction[2]);
  if (!(size > 1e-9)) return std::nullopt;
  out.direction = {static_cast<double>(direction[0] / size),
                   static_cast<double>(direction[1] / size),
                   static_cast<double>(direction[2] / size)};
  return out;
}
}  // namespace

Result<IntersectionChartEvaluation> EvaluateIntersectionChart(
    const Model& model, NodeId curve, double tolerance,
    double normal_refinement_tolerance) {
  if (!std::isfinite(tolerance) || tolerance < 0 ||
      !std::isfinite(normal_refinement_tolerance) ||
      normal_refinement_tolerance < 0)
    return Result<IntersectionChartEvaluation>::Err(
        {ErrorCode::kInvalidOptions, 0,
         "Intersection chart requires a nonnegative finite distance "
         "tolerance"});
  const auto* node = model.FindNode(curve);
  if (!node || node->node_type != 38)
    return Result<IntersectionChartEvaluation>::Err(
        Invalid("Intersection chart requires an INTERSECTION node"));
  if (!node->geometry)
    return Result<IntersectionChartEvaluation>::Err(
        {ErrorCode::kUnsupportedFormat, node->source_offset,
         "Intersection chart definition has no typed payload"});
  const auto& intersection = std::get<IntersectionCurveGeometry>(
      model.geometry()[*node->geometry].payload);
  const auto& chart = intersection.chart;
  constexpr std::size_t kMaxCoordinateScalars = 1000000;
  const auto count = chart.positions.size();
  if (count > kMaxCoordinateScalars / 3)
    return Result<IntersectionChartEvaluation>::Err(
        {ErrorCode::kResourceLimit, node->source_offset,
         "Intersection chart exceeds coordinate value limit"});
  if (count < 2 || !std::isfinite(chart.base_parameter) ||
      !std::isfinite(chart.base_scale) || chart.base_scale <= 0)
    return Result<IntersectionChartEvaluation>::Err(
        Invalid("Invalid intersection chart count or base parameter/scale"));
  // Borrowed surface pointers remain valid throughout this const Model call.
  std::array<const GeometryObject*, 2> surfaces{};
  for (std::size_t side = 0; side < surfaces.size(); ++side) {
    const auto surface = InvertibleSurface(model, intersection.surfaces[side]);
    if (!surface.ok())
      return Result<IntersectionChartEvaluation>::Err(surface.error());
    surfaces[side] = surface.value();
  }
  IntersectionChartEvaluation result;
  result.surface_parameters.reserve(count);
  result.tangents.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    std::array<SurfaceParameters, 2> parameters{};
    std::array<Vector3, 2> normals{};
    for (std::size_t side = 0; side < surfaces.size(); ++side) {
      const auto invert = [&](double goal) {
        return i == 0 ? InvertSurface(model, surfaces[side]->source,
                                      chart.positions[i], goal)
                      : InvertSurface(
                            model, surfaces[side]->source, chart.positions[i],
                            goal,
                            SurfaceParameterSeed{
                                result.surface_parameters.back()[side].u,
                                result.surface_parameters.back()[side].v});
      };
      const double goal = normal_refinement_tolerance > 0
                              ? std::min(tolerance, normal_refinement_tolerance)
                              : tolerance;
      auto uv = invert(goal);
      if (!uv.ok() && goal < tolerance &&
          uv.error().code == ErrorCode::kInvalidRecord) {
        // The preferred solve goal must not remove the independently requested
        // membership allowance for approximate stored chart positions.
        uv = invert(tolerance);
        ++result.normal_refinement_fallbacks;
      }
      if (!uv.ok())
        return Result<IntersectionChartEvaluation>::Err(
            AtPoint(uv.error(), i, side));
      parameters[side] = uv.value();
      const auto normal =
          EvaluateSurfaceNormal(model, surfaces[side]->source,
                                parameters[side].u, parameters[side].v);
      if (!normal.ok())
        return Result<IntersectionChartEvaluation>::Err(
            AtPoint(normal.error(), i, side));
      normals[side] = normal.value();
    }
    const auto tangent =
        internal::UnitCrossProduct(normals[0], normals[1], false);
    if (!tangent.ok())
      return Result<IntersectionChartEvaluation>::Err(Invalid(
          "Intersection chart has parallel or unresolvable surface normals"));
    result.surface_parameters.push_back(parameters);
    result.tangents.push_back(tangent.value());
  }
  auto parameterized = ParameterizeIntersectionChart(chart, result.tangents);
  if (!parameterized.ok())
    return Result<IntersectionChartEvaluation>::Err(parameterized.error());
  result.parameterization = std::move(parameterized).value();
  for (const bool at_end : {false, true})
    result.terminators[at_end ? 1 : 0] =
        FindTerminator(model, intersection, result, at_end, tolerance);
  return Result<IntersectionChartEvaluation>::Ok(std::move(result));
}
}  // namespace openparasolid
