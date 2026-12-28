// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "spline_intersection.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "nurbs_patch.h"
#include "nurbs_wire.h"
#include "openparasolid/evaluate.h"
#include "sweep_bounds.h"
#include "tolerant_spline.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
constexpr unsigned kMaxTrimDepth = 64;
constexpr unsigned kMaxDegree = 7;

const GeometryObject* Object(const Model& model, NodeId id) {
  const auto* node = model.FindNode(id);
  return node && node->geometry ? &model.geometry()[*node->geometry] : nullptr;
}
const GeometryObject* Intersection(const Model& model, NodeId id) {
  for (unsigned depth = 0; depth < kMaxTrimDepth; ++depth) {
    const auto* object = Object(model, id);
    if (!object) return nullptr;
    const auto* trim = std::get_if<TrimmedCurveGeometry>(&object->payload);
    if (!trim)
      return std::holds_alternative<IntersectionCurveGeometry>(object->payload)
                 ? object
                 : nullptr;
    id = trim->basis_curve;
  }
  return nullptr;
}
double Distance(Vector3 a, Vector3 b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
ParseError Limit() {
  return {ErrorCode::kResourceLimit, 0,
          "Spline intersection work budget exhausted"};
}
// The squared distance of a Bezier span from the axis is a polynomial of twice
// its degree. Its Bernstein coefficients enclose it.
bool OnCylinder(const std::vector<Vector3>& points,
                const CylinderGeometry& cylinder, double tolerance) {
  const auto degree = points.size() - 1;
  const auto axis = b::Vec(cylinder.axis);
  const auto length2 = b::Dot(axis, axis);
  std::vector<b::Vector> across;
  for (const auto& point : points)
    across.push_back(b::Cross(b::Diff(point, cylinder.origin), axis));
  std::vector<b::Interval> choose{b::Exact(1)};
  for (std::size_t i = 0; i < 2 * degree; ++i)
    choose.push_back(
        b::Div(b::Mul(choose.back(),
                      b::Exact(static_cast<long double>(2 * degree - i))),
               b::Exact(static_cast<long double>(i + 1))));
  std::vector<b::Interval> binomial{b::Exact(1)};
  for (std::size_t i = 0; i < degree; ++i)
    binomial.push_back(b::Div(
        b::Mul(binomial.back(), b::Exact(static_cast<long double>(degree - i))),
        b::Exact(static_cast<long double>(i + 1))));
  const auto radius = b::Exact(cylinder.radius), gap = b::Exact(tolerance);
  const auto square = b::Mul(radius, radius);
  // | |p| - r | < d follows from | p^2 - r^2 | < d (2r - d).
  const auto limit = b::Mul(gap, b::Sub(b::Add(radius, radius), gap));
  for (std::size_t k = 0; k <= 2 * degree; ++k) {
    b::Interval sum{};
    for (std::size_t i = k > degree ? k - degree : 0; i <= std::min(k, degree);
         ++i)
      sum = b::Add(sum, b::Mul(b::Mul(binomial[i], binomial[k - i]),
                               b::Dot(across[i], across[k - i])));
    const auto excess = b::Sub(b::Div(b::Div(sum, choose[k]), length2), square);
    if (!b::Valid(excess) ||
        std::max(std::abs(excess.low), std::abs(excess.high)) >= limit.low)
      return false;
  }
  return true;
}
Result<bool> OnCylinder(const NurbsCurveGeometry& line,
                        const CylinderGeometry& cylinder, double tolerance,
                        uint64_t& checks) {
  using Return = Result<bool>;
  struct Piece {
    double a, b;
    unsigned depth;
  };
  std::vector<Piece> pending;
  for (std::size_t i = 0; i + 1 < line.axis.knots.size(); ++i)
    pending.push_back({line.axis.knots[i], line.axis.knots[i + 1], 0});
  while (!pending.empty()) {
    const auto piece = pending.back();
    pending.pop_back();
    if (!b::Spend(checks, 1024)) return Return::Err(Limit());
    const auto span = RestrictNurbsWire(line, piece.a, piece.b, checks);
    if (!span.ok()) return Return::Err(span.error());
    std::vector<Vector3> points;
    const auto& values = span.value().controls.values;
    for (std::size_t i = 0; i + 2 < values.size(); i += 3)
      points.push_back({values[i], values[i + 1], values[i + 2]});
    if (points.size() != line.axis.degree + 1u) return Return::Ok(false);
    if (OnCylinder(points, cylinder, tolerance)) continue;
    const double middle = std::midpoint(piece.a, piece.b);
    if (piece.depth >= 12 || middle == piece.a || middle == piece.b)
      return Return::Ok(false);
    pending.push_back({piece.a, middle, piece.depth + 1});
    pending.push_back({middle, piece.b, piece.depth + 1});
  }
  return Return::Ok(true);
}
// The other parameter of a point next to the knot line of `axis` at `at`.
std::optional<double> Beside(const NurbsSurfaceGeometry& surface, bool along_u,
                             double at, Vector3 point, double tolerance) {
  const GeometryPayload payload{surface};
  const auto uv = InvertSurface(payload, point, tolerance);
  if (!uv.ok()) return std::nullopt;
  const double other = along_u ? uv.value().u : uv.value().v;
  const auto foot = along_u ? EvaluateSurface(payload, other, at)
                            : EvaluateSurface(payload, at, other);
  if (!foot.ok() || !(Distance(foot.value().position, point) <= tolerance))
    return std::nullopt;
  return other;
}
// A knot line at `at` between the start and the end of the first fin.
struct KnotLine {
  bool along_u;
  double at, first, last;
  NurbsCurveGeometry curve;
};
// The first knot line that passes both vertices and that `accept` proves.
template <typename Accept>
Result<std::optional<IntersectionCurveRecovery>> AlongKnots(
    NodeId edge, const std::vector<const BoundFinGeometry*>& fins,
    const NurbsSurfaceGeometry& surface, Vector3 start, Vector3 end,
    double tolerance, uint64_t& checks, Accept accept) {
  using Return = Result<std::optional<IntersectionCurveRecovery>>;
  if (surface.controls.rational || surface.u.degree > kMaxDegree ||
      surface.v.degree > kMaxDegree)
    return Return::Ok(std::nullopt);
  for (const bool along_u : {false, true})
    for (const double at : (along_u ? surface.v : surface.u).knots) {
      if (!b::Spend(checks, 4096)) return Return::Err(Limit());
      const auto first = Beside(surface, along_u, at, start, tolerance),
                 last = Beside(surface, along_u, at, end, tolerance);
      if (!first || !last || *first == *last) continue;
      const auto line = ParameterLine(surface, along_u, at, checks);
      if (!line.ok()) return Return::Err(line.error());
      auto part = RestrictNurbsWire(line.value(), *first, *last, checks);
      if (!part.ok()) return Return::Err(part.error());
      const KnotLine knot{along_u, at, *first, *last, std::move(part).value()};
      const auto accepted = accept(knot);
      if (!accepted.ok()) return Return::Err(accepted.error());
      if (!accepted.value()) continue;
      IntersectionCurveRecovery out{edge, knot.curve, {}};
      for (const auto* fin : fins) {
        const bool same = fin->use.sense == fins.front()->use.sense;
        out.uses.push_back({fin->use.fin, same ? knot.first : knot.last,
                            same ? knot.last : knot.first});
      }
      return Return::Ok(std::move(out));
    }
  return Return::Ok(std::nullopt);
}
Result<std::optional<IntersectionCurveRecovery>> RecoverIntersection(
    const Model& model, NodeId edge,
    const std::vector<const BoundFinGeometry*>& fins,
    const GeometryObject& source, Vector3 start, Vector3 end, double tolerance,
    uint64_t& checks) {
  using Return = Result<std::optional<IntersectionCurveRecovery>>;
  const auto& intersection =
      std::get<IntersectionCurveGeometry>(source.payload);
  const NurbsSurfaceGeometry* surface = nullptr;
  const CylinderGeometry* cylinder = nullptr;
  for (const auto id : intersection.surfaces) {
    const auto* object = Object(model, id);
    if (!object) return Return::Ok(std::nullopt);
    if (const auto* s = std::get_if<NurbsSurfaceGeometry>(&object->payload))
      surface = s;
    if (const auto* c = std::get_if<CylinderGeometry>(&object->payload))
      cylinder = c;
  }
  const auto& use = *fins.front();
  if (!surface || !cylinder || !use.intersection ||
      !(cylinder->radius > tolerance))
    return Return::Ok(std::nullopt);
  const auto chart = EvaluateIntersectionChart(
      model, source.source, use.intersection->chart_tolerance,
      use.intersection->solve_tolerance);
  if (!chart.ok()) return Return::Err(chart.error());
  const auto& parameters = chart.value().parameterization.parameters;
  return AlongKnots(
      edge, fins, *surface, start, end, tolerance, checks,
      [&](const KnotLine& line) -> Result<bool> {
        // The chart selects one of several intersections.
        double before = line.first;
        for (std::size_t i = 0; i < parameters.size(); ++i) {
          const auto k = use.end > use.start ? i : parameters.size() - 1 - i;
          const auto point = intersection.chart.positions[k];
          if (!(parameters[k] > std::min(use.start, use.end)) ||
              !(parameters[k] < std::max(use.start, use.end)) ||
              Distance(point, start) <= tolerance ||
              Distance(point, end) <= tolerance)
            continue;
          if (!b::Spend(checks, 1024)) return Result<bool>::Err(Limit());
          const auto other =
              Beside(*surface, line.along_u, line.at, point, tolerance);
          if (!other || (*other > before) != (line.last > line.first) ||
              (*other < line.last) != (line.last > line.first))
            return Result<bool>::Ok(false);
          before = *other;
        }
        return OnCylinder(line.curve, *cylinder, tolerance, checks);
      });
}
// The curve of the edge is a straight line in the parameter space of the
// surface of one face, the other face lies on a B-surface.
Result<std::optional<IntersectionCurveRecovery>> RecoverSurfaceCurve(
    const Model& model, NodeId edge,
    const std::vector<const BoundFinGeometry*>& fins, Vector3 start,
    Vector3 end, double tolerance, uint64_t& checks) {
  using Return = Result<std::optional<IntersectionCurveRecovery>>;
  const double allowance = tolerance / 1024;
  for (const unsigned i : {0, 1}) {
    const auto* object = Object(model, fins[1 - i]->surface);
    const auto* surface =
        object ? std::get_if<NurbsSurfaceGeometry>(&object->payload) : nullptr;
    if (!surface) continue;
    const auto lifted = LiftParameterCurve(model, *fins[i], allowance, checks);
    if (!lifted.ok()) return Return::Err(lifted.error());
    if (!lifted.value()) continue;
    const auto& curve = *lifted.value();
    return AlongKnots(
        edge, fins, *surface, start, end, tolerance, checks,
        [&](const KnotLine& line) -> Result<bool> {
          const GeometryPayload payload{line.curve};
          const auto follows = FollowsCurve(
              {&payload, i ? line.last : line.first,
               i ? line.first : line.last},
              curve.curve, curve.backward, tolerance - allowance, checks);
          if (follows.ok() || follows.error().code == ErrorCode::kResourceLimit)
            return follows;
          return Result<bool>::Ok(false);
        });
  }
  return Return::Ok(std::nullopt);
}
}  // namespace
Result<std::vector<IntersectionCurveRecovery>> RecoverSplineIntersections(
    const Model& model, const BodyGeometryBinding& body, double tolerance,
    uint64_t& remaining_checks) {
  using Return = Result<std::vector<IntersectionCurveRecovery>>;
  std::map<uint32_t, std::vector<const BoundFinGeometry*>> edges;
  for (const auto& face : body.faces)
    for (const auto& loop : face.loops)
      for (const auto& fin : loop.fins)
        if (!fin.use.fin_curve.value &&
            fin.use.start_vertex != fin.use.end_vertex)
          edges[fin.use.edge.value].push_back(&fin);
  std::map<uint32_t, Vector3> vertices;
  for (const auto& vertex : body.vertices)
    vertices.emplace(vertex.vertex.value, vertex.position);
  std::vector<IntersectionCurveRecovery> out;
  for (const auto& [id, fins] : edges) {
    if (fins.size() != 2 || fins[0]->use.sense == fins[1]->use.sense) continue;
    const auto start = vertices.find(fins[0]->use.start_vertex.value),
               end = vertices.find(fins[0]->use.end_vertex.value);
    if (start == vertices.end() || end == vertices.end()) continue;
    const auto* source = Intersection(model, fins[0]->curve);
    auto recovered =
        source ? RecoverIntersection(model, NodeId{id}, fins, *source,
                                     start->second, end->second, tolerance,
                                     remaining_checks)
               : RecoverSurfaceCurve(model, NodeId{id}, fins, start->second,
                                     end->second, tolerance, remaining_checks);
    if (!recovered.ok())
      return Return::Err({recovered.error().code, recovered.error().offset,
                          "STEP intersection edge " + std::to_string(id) +
                              ": " + recovered.error().message});
    if (recovered.value()) out.push_back(std::move(*recovered.value()));
  }
  return Return::Ok(std::move(out));
}
}  // namespace openswstep::internal
