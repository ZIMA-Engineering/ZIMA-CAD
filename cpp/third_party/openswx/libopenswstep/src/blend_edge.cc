// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "blend_edge.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <string>
#include <utility>

#include "openparasolid/evaluate.h"
#include "sweep_bounds.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
ParseError Failure(const char* message) {
  return {ErrorCode::kUnsupportedFormat, 0, message};
}
ParseError Limit() {
  return {ErrorCode::kResourceLimit, 0, "Blend edge work budget exhausted"};
}
const GeometryObject* Object(const Model& model, NodeId id) {
  const auto* node = model.FindNode(id);
  return node && node->geometry ? &model.geometry()[*node->geometry] : nullptr;
}
template <typename T>
const T* As(const Model& model, NodeId id) {
  const auto* object = Object(model, id);
  return object ? std::get_if<T>(&object->payload) : nullptr;
}
bool IsAnalytic(const Model& model, NodeId id) {
  return As<PlaneGeometry>(model, id) || As<CylinderGeometry>(model, id) ||
         As<ConeGeometry>(model, id) || As<SphereGeometry>(model, id) ||
         As<TorusGeometry>(model, id);
}
// The curve below its trims, which keep its parameters.
const GeometryObject* Untrimmed(const Model& model, NodeId id) {
  constexpr unsigned kMaxDepth = 64;
  for (unsigned depth = 0; depth <= kMaxDepth; ++depth) {
    const auto* object = Object(model, id);
    const auto* trim =
        object ? std::get_if<TrimmedCurveGeometry>(&object->payload) : nullptr;
    if (!trim) return object;
    id = trim->basis_curve;
  }
  return nullptr;
}
// A blend boundary stands for the blend beyond the edge.
NodeId FaceSurface(const Model& model, NodeId id) {
  const auto* bound = As<BlendBoundGeometry>(model, id);
  return bound ? bound->blend : id;
}
// Files can store equal surfaces twice, one for the face and one for the
// intersection. Only the kinds are compared here: the curve is proven against
// the surface of the face.
bool SameSupport(const Model& model, NodeId a, NodeId c) {
  if (a == c) return true;
  const auto *x = Object(model, a), *y = Object(model, c);
  return x && y && x->payload.index() == y->payload.index();
}
bool IsBlendEdge(const Model& model, const IntersectionCurveGeometry& c) {
  bool special = false;
  for (const auto id : c.surfaces) {
    const auto surface = FaceSurface(model, id);
    if (As<BlendedEdgeGeometry>(model, surface) ||
        As<NurbsSurfaceGeometry>(model, surface))
      special = true;
    else if (!IsAnalytic(model, surface))
      return false;
  }
  const auto open = [](const IntersectionLimit& limit) {
    return limit.type == 'L' || limit.type == 'T';
  };
  return special && open(c.start) && open(c.end);
}
Vector3 Along(Vector3 p, Vector3 d, double s) {
  return {p.x + s * d.x, p.y + s * d.y, p.z + s * d.z};
}
Result<IntersectionCurveRecovery> Recover(
    const Model& model, const GeometryObject& source,
    const std::array<const BoundFinGeometry*, 2>& uses, double tolerance,
    uint64_t& checks) {
  using Return = Result<IntersectionCurveRecovery>;
  const auto &x = *uses[0], &y = *uses[1];
  if (!x.intersection || !y.intersection || x.curve != y.curve ||
      x.use.fin_curve.value || y.use.fin_curve.value ||
      x.use.sense == y.use.sense || x.start != y.end || x.end != y.start ||
      x.use.start_vertex != y.use.end_vertex ||
      x.use.end_vertex != y.use.start_vertex || !x.use.start_vertex.value ||
      !x.use.end_vertex.value || x.start == x.end)
    return Return::Err(
        Failure("Blend edges require paired accurate fins with vertices"));
  const auto& curve = std::get<IntersectionCurveGeometry>(source.payload);
  const std::array<NodeId, 2> surfaces{FaceSurface(model, curve.surfaces[0]),
                                       FaceSurface(model, curve.surfaces[1])};
  const auto same = [&](const BoundFinGeometry& use, unsigned i) {
    return SameSupport(model, use.surface, surfaces[i]);
  };
  if (!(same(x, 0) && same(y, 1)) && !(same(x, 1) && same(y, 0)))
    return Return::Err(Failure("Blend edge supports disagree with its faces"));
  const auto options = *x.intersection;
  const auto chart = EvaluateIntersectionChart(
      model, source.source, options.chart_tolerance, options.solve_tolerance);
  if (!chart.ok()) return Return::Err(chart.error());
  const double first = std::min(x.start, x.end),
               last = std::max(x.start, x.end);
  const auto evaluate = [&](double t) -> Result<CurveEvaluation> {
    if (!b::Spend(checks, 128)) return Result<CurveEvaluation>::Err(Limit());
    return EvaluateIntersectionCurve(model, source.source, t, options);
  };
  // Stored trims can differ from the ends of the chart by rounding errors.
  const double rounding = 1e-9 * (last - first);
  std::vector<double> knots{first};
  for (const double t : chart.value().parameterization.parameters)
    if (t > first + rounding && t < last - rounding) knots.push_back(t);
  knots.push_back(last);

  NurbsCurveGeometry out;
  out.axis.degree = 3;
  out.axis.knots = {first};
  out.axis.multiplicities = {4};
  out.controls.dimension = 3;
  auto& values = out.controls.values;
  const auto append = [&](Vector3 p) {
    values.insert(values.end(), {p.x, p.y, p.z});
  };
  auto left = evaluate(first);
  if (!left.ok()) return Return::Err(left.error());
  append(left.value().position);
  struct Piece {
    double low, high;
    CurveEvaluation left, right;
    unsigned depth;
  };
  for (std::size_t i = 1; i < knots.size(); ++i) {
    const auto right = evaluate(knots[i]);
    if (!right.ok()) return Return::Err(right.error());
    std::vector<Piece> pending{
        {knots[i - 1], knots[i], left.value(), right.value(), 0}};
    left = right;
    while (!pending.empty()) {
      const auto part = pending.back();
      pending.pop_back();
      const double h = (part.high - part.low) / 3,
                   mid = std::midpoint(part.low, part.high);
      const auto p = Along(part.left.position, part.left.first_derivative, h),
                 q = Along(part.right.position, part.right.first_derivative,
                           -h);
      const auto center = evaluate(mid);
      if (!center.ok()) return Return::Err(center.error());
      const auto &l = part.left.position, &r = part.right.position,
                 &c = center.value().position;
      const double gap = std::hypot((l.x + 3 * p.x + 3 * q.x + r.x) / 8 - c.x,
                                    (l.y + 3 * p.y + 3 * q.y + r.y) / 8 - c.y,
                                    (l.z + 3 * p.z + 3 * q.z + r.z) / 8 - c.z);
      // The error of such a cubic is largest near the middle.
      if (gap <= tolerance / 64) {
        append(p);
        append(q);
        append(r);
        out.axis.knots.push_back(part.high);
        out.axis.multiplicities.push_back(3);
        continue;
      }
      constexpr unsigned kMaxDepth = 16;
      if (part.depth >= kMaxDepth || mid == part.low || mid == part.high)
        return Return::Err(Failure("Blend edge is not smooth"));
      pending.push_back(
          {mid, part.high, center.value(), part.right, part.depth + 1});
      pending.push_back(
          {part.low, mid, part.left, center.value(), part.depth + 1});
    }
  }
  out.axis.multiplicities.back() = 4;
  out.axis.control_count = static_cast<uint32_t>(values.size() / 3);
  IntersectionCurveRecovery result{x.use.edge, std::move(out), {}};
  for (const auto* use : uses)
    result.uses.push_back({use->use.fin, use->start, use->end});
  return Return::Ok(std::move(result));
}
}  // namespace

Result<std::vector<IntersectionCurveRecovery>> RecoverBlendEdges(
    const Model& model, const BodyGeometryBinding& body, double tolerance,
    uint64_t& remaining_checks, const std::set<uint32_t>& skipped_edges) {
  using Return = Result<std::vector<IntersectionCurveRecovery>>;
  std::map<uint32_t, std::vector<const BoundFinGeometry*>> edges;
  for (const auto& face : body.faces)
    for (const auto& loop : face.loops)
      for (const auto& fin : loop.fins) {
        const auto* object = Untrimmed(model, fin.curve);
        const auto* curve =
            object ? std::get_if<IntersectionCurveGeometry>(&object->payload)
                   : nullptr;
        if (curve && !skipped_edges.contains(fin.use.edge.value) &&
            IsBlendEdge(model, *curve))
          edges[fin.use.edge.value].push_back(&fin);
      }
  std::vector<IntersectionCurveRecovery> out;
  for (const auto& [edge, uses] : edges) {
    if (uses.size() != 2)
      return Return::Err(Failure("Blend edges require two face uses"));
    auto recovered = Recover(model, *Untrimmed(model, uses[0]->curve),
                             {uses[0], uses[1]}, tolerance, remaining_checks);
    if (!recovered.ok()) {
      auto error = recovered.error();
      error.message = "Edge " + std::to_string(edge) + ": " + error.message;
      return Return::Err(std::move(error));
    }
    out.push_back(std::move(recovered).value());
  }
  return Return::Ok(std::move(out));
}
}  // namespace openswstep::internal
