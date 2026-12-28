// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "evaluate_internal.h"
#include "geometry_cache.h"

namespace openparasolid::internal {
namespace {
using Vector = std::array<long double, 3>;
constexpr unsigned kMaxTrimDepth = 64;
ParseError Invalid(const char* message) {
  return {ErrorCode::kInvalidRecord, 0, message};
}
ParseError Unsupported(const char* message) {
  return {ErrorCode::kUnsupportedFormat, 0, message};
}
Vector Read(Vector3 p) { return {p.x, p.y, p.z}; }
Vector3 Write(const Vector& p) {
  return {static_cast<double>(p[0]), static_cast<double>(p[1]),
          static_cast<double>(p[2])};
}
long double Dot(const Vector& a, const Vector& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vector Cross(const Vector& a, const Vector& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}
long double Length(const Vector& a) { return std::hypot(a[0], a[1], a[2]); }
Vector Sum(long double f, const Vector& a, long double g, const Vector& b) {
  return {f * a[0] + g * b[0], f * a[1] + g * b[1], f * a[2] + g * b[2]};
}
const GeometryObject* Object(const Model& model, NodeId id) {
  const auto* node = model.FindNode(id);
  return node && node->geometry ? &model.geometry()[*node->geometry] : nullptr;
}
bool KnownSense(const GeometryObject* object) {
  return object && object->sense &&
         (*object->sense == '+' || *object->sense == '-');
}
}  // namespace
// A supporting surface and its parallel surface that carries the ball center.
struct Support {
  GeometryPayload base, parallel;  // equal for a B-surface or a blend
  double distance = 0;             // along the natural normal
  double base_distance = 0;  // of a B-surface or blend that is offset itself
  double sign = 1;           // of the sense normal
  bool nurbs = false;
  // Between the parameters of the base and the parallel surface. A ball that is
  // larger than a tube reaches the parallel surface on the opposite side.
  SurfaceParameterSeed turn{0, 0};
  std::shared_ptr<const Blend> blend;
  // A cliff edge instead of a surface. Its sense is part of the direction.
  std::optional<GeometryPayload> edge;
};
struct Blend {
  std::array<Support, 2> support;
  std::array<double, 2> range;
  double radius = 0;
  NodeId spine;
  // V runs from the second surface to the first one. XT describes the opposite,
  // but the curves on blends and the normals of transmitted models agree.
  bool swapped = true;
  IntersectionEvaluationOptions options;
  double tolerance = 0;
  // Of a spine that is an intersection; one evaluation needs it many times.
  std::optional<IntersectionChartEvaluation> chart;
  // The side of the spine on the parallel surface of each support.
  std::array<std::optional<std::size_t>, 2> side;
};
namespace {
using BlendPointer = std::shared_ptr<const Blend>;
Result<BlendPointer> PrepareBlend(const Model& model, NodeId id);
Result<SurfaceEvaluation> EvaluatePrepared(const Model& model,
                                           const Blend& blend, double distance,
                                           double u, double v);
Result<SurfaceParameters> InvertPrepared(
    const Model& model, const Blend& blend, double distance, Vector3 point,
    double tolerance, std::optional<SurfaceParameterSeed> seed);
// A cliff edge is stored as a blend of the radius zero around the edge curve.
bool IsCliffEdge(const GeometryObject* object) {
  const auto* blend =
      object ? std::get_if<BlendedEdgeGeometry>(&object->payload) : nullptr;
  return blend && blend->type == 'R' && blend->ranges[0] == 0 &&
         blend->ranges[1] == 0;
}
Result<Support> ReadCliffEdge(const Model& model, NodeId curve) {
  using Return = Result<Support>;
  const auto* object = Object(model, curve);
  if (!object || (!std::holds_alternative<LineGeometry>(object->payload) &&
                  !std::holds_alternative<CircleGeometry>(object->payload)))
    return Return::Err(Unsupported("Cliff edges must be straight or circular"));
  Support out;
  out.edge = object->payload;
  return Return::Ok(std::move(out));
}
// Shifts a tube beyond its center line. The result is a regular tube again.
void ShiftThroughCenter(Support& s) {
  if (auto* cylinder = std::get_if<CylinderGeometry>(&s.parallel)) {
    const double radius = cylinder->radius + s.distance;
    if (!(radius < 0)) return;
    cylinder->radius = -radius;
    s.turn.u = std::numbers::pi;
  } else if (auto* torus = std::get_if<TorusGeometry>(&s.parallel)) {
    const double radius = torus->minor_radius + s.distance;
    if (!(radius < 0) || !(-radius < torus->major_radius)) return;
    torus->minor_radius = -radius;
    s.turn.v = std::numbers::pi;
  }
}
Result<Support> ReadSupport(const Model& model, NodeId id, double range) {
  using Return = Result<Support>;
  const auto* object = Object(model, id);
  if (!object) return Return::Err(Unsupported("Untyped blend support"));
  if (!KnownSense(object))
    return Return::Err(Unsupported("Blend support sense is unknown"));
  if (IsCliffEdge(object))
    return ReadCliffEdge(model,
                         std::get<BlendedEdgeGeometry>(object->payload).spine);
  Support out;
  auto base = std::holds_alternative<OffsetSurfaceGeometry>(object->payload)
                  ? ResolveOffsetSurface(model, id, std::nullopt,
                                         &out.base_distance, &id)
                  : Result<GeometryPayload>::Ok(object->payload);
  if (!base.ok()) return Return::Err(base.error());
  out.base = std::move(base).value();
  out.parallel = out.base;
  out.sign = *object->sense == '-' ? -1 : 1;
  out.distance = out.sign * range;
  out.nurbs = std::holds_alternative<NurbsSurfaceGeometry>(out.base);
  if (std::holds_alternative<BlendedEdgeGeometry>(out.base)) {
    auto blend = PrepareBlend(model, id);
    if (!blend.ok()) return Return::Err(blend.error());
    out.blend = std::move(blend).value();
    return Return::Ok(std::move(out));
  }
  if (!out.nurbs) ShiftThroughCenter(out);
  if (!out.nurbs && out.turn.u == 0 && out.turn.v == 0)
    if (auto error = ShiftAnalyticSurface(out.parallel, out.distance))
      return Return::Err({error->code, 0, "Blend support is not supported"});
  return Return::Ok(std::move(out));
}
Result<SurfaceEvaluation> OnSupport(const Model& model, const Support& s,
                                    bool parallel, SurfaceParameterSeed uv) {
  if (s.blend)
    return EvaluatePrepared(model, *s.blend,
                            s.base_distance + (parallel ? s.distance : 0), uv.u,
                            uv.v);
  if (!s.nurbs)
    return parallel
               ? EvaluateSurface(s.parallel, uv.u + s.turn.u, uv.v + s.turn.v)
               : EvaluateSurface(s.base, uv.u, uv.v);
  return EvaluateNurbsOffset(std::get<NurbsSurfaceGeometry>(s.base),
                             s.base_distance + (parallel ? s.distance : 0),
                             uv.u, uv.v);
}
Result<SurfaceParameters> FootOf(const Model& model, const Support& s,
                                 Vector3 center, double tolerance,
                                 std::optional<SurfaceParameterSeed> seed) {
  if (s.blend)
    return InvertPrepared(model, *s.blend, s.base_distance + s.distance, center,
                          tolerance, seed);
  if (!s.nurbs) {
    const auto uv = InvertSurface(s.parallel, center, tolerance);
    if (!uv.ok()) return uv;
    return Result<SurfaceParameters>::Ok({uv.value().u - s.turn.u,
                                          uv.value().v - s.turn.v,
                                          uv.value().residual});
  }
  return InvertNurbsOffset(std::get<NurbsSurfaceGeometry>(s.base),
                           s.base_distance + s.distance, center, tolerance,
                           seed);
}
// The ball at one spine parameter. `change` is the derivative by it.
struct Contact {
  Vector point, change;
  Vector normal;  // unit, in the direction of the surface sense
  SurfaceEvaluation base, parallel;
};
// The contact with a cliff edge: its point closest to the center.
Result<Contact> OnEdge(const GeometryPayload& edge, const Vector& center,
                       const Vector& change, double range, double tolerance) {
  using Return = Result<Contact>;
  Contact out{};
  if (const auto* line = std::get_if<LineGeometry>(&edge)) {
    const auto d = Read(line->direction), o = Read(line->origin);
    const auto dd = Dot(d, d);
    out.point = Sum(1, o, Dot(Sum(1, center, -1, o), d) / dd, d);
    out.change = Sum(Dot(change, d) / dd, d, 0, d);
  } else {
    // The radial direction turns with the part of the change along the circle.
    const auto& circle = std::get<CircleGeometry>(edge);
    const auto o = Read(circle.center), n = Read(circle.normal);
    const auto d = Sum(1, center, -1, o);
    const auto flat = Sum(1, d, -Dot(d, n) / Dot(n, n), n);
    const auto size = Length(flat);
    if (!(size > 1e-9 * circle.radius))
      return Return::Err(Invalid("Blend center lies on the axis of its edge"));
    const auto radial = Sum(1 / size, flat, 0, n);
    auto along = Cross(n, radial);
    along = Sum(1 / Length(along), along, 0, n);
    out.point = Sum(1, o, circle.radius, radial);
    out.change = Sum(circle.radius * Dot(change, along) / size, along, 0, n);
  }
  out.normal = Sum(1 / static_cast<long double>(range), center,
                   -1 / static_cast<long double>(range), out.point);
  const auto length = Length(out.normal);
  if (!(std::abs(length - 1) * std::abs(range) <= tolerance))
    return Return::Err(Invalid("Blend center is not at its radius"));
  out.normal = Sum(1 / length, out.normal, 0, out.normal);
  return Return::Ok(out);
}
struct Ball {
  Vector center, change;
  std::array<Contact, 2> contact;
};
Result<CurveEvaluation> SpineAt(const Model& model, const Blend& blend,
                                double u) {
  if (!blend.chart) return EvaluateCurve(model, blend.spine, u, blend.options);
  auto at = EvaluatePreparedIntersection(model, blend.spine, *blend.chart, u,
                                         blend.options);
  if (!at.ok()) return Result<CurveEvaluation>::Err(at.error());
  return Result<CurveEvaluation>::Ok(at.value().curve);
}
// The parameters of the center on a parallel surface at the closest chart
// point. Offsets share the parameters of their basis.
std::optional<SurfaceParameterSeed> FootSeed(const Blend& blend,
                                             unsigned support, double u) {
  if (!blend.chart || !blend.side[support]) return std::nullopt;
  const auto& parameters = blend.chart->parameterization.parameters;
  auto next = std::lower_bound(parameters.begin(), parameters.end(), u);
  if (next == parameters.end() ||
      (next != parameters.begin() && u - *(next - 1) < *next - u))
    --next;
  const auto index = static_cast<std::size_t>(next - parameters.begin());
  const auto& uv = blend.chart->surface_parameters[index][*blend.side[support]];
  return SurfaceParameterSeed{uv.u, uv.v};
}
Result<Blend> ReadBlend(const Model& model, NodeId id) {
  using Return = Result<Blend>;
  const auto* object = Object(model, id);
  const auto* source =
      object ? std::get_if<BlendedEdgeGeometry>(&object->payload) : nullptr;
  if (!source) return Return::Err(Invalid("Blend target is not a blend"));
  if (source->type != 'R' && source->type != 'E')
    return Return::Err(
        Unsupported("Only rolling ball and cliff edge blends are supported"));
  if (source->limits[0].value || source->limits[1].value)
    return Return::Err(Unsupported("Blends with limits are not supported"));
  Blend out;
  out.range = source->ranges;
  out.radius = std::abs(out.range[0]);
  if (!(out.radius > 0) ||
      std::abs(std::abs(out.range[1]) - out.radius) > 1e-12 * out.radius)
    return Return::Err(
        Unsupported("Blends require one nonzero constant radius"));
  out.spine = source->spine;
  auto spine = Object(model, out.spine);
  if (!KnownSense(spine))
    return Return::Err(Unsupported("Blend spine is unsupported"));
  out.swapped = *spine->sense == '+';
  for (unsigned i = 0; i < 2; ++i) {
    auto support = ReadSupport(model, source->surfaces[i], out.range[i]);
    if (!support.ok()) return Return::Err(support.error());
    out.support[i] = std::move(support).value();
  }
  if ((out.support[0].edge.has_value() != out.support[1].edge.has_value()) !=
      (source->type == 'E'))
    return Return::Err(
        Unsupported("Blend type does not match its number of cliff edges"));
  // The payload functions take no options. Stored charts are far more accurate
  // than this fraction of the radius; the solution is limited by rounding.
  out.options.chart_tolerance = 1e-4 * out.radius;
  out.options.solve_tolerance = 1e-10 * out.radius;
  out.options.chart_parameter_tolerance = 1e-6 * out.radius;
  out.tolerance = 1e-7 * out.radius;
  if (const auto* curve =
          std::get_if<IntersectionCurveGeometry>(&spine->payload)) {
    auto chart =
        EvaluateIntersectionChart(model, out.spine, out.options.chart_tolerance,
                                  out.options.solve_tolerance);
    if (!chart.ok()) return Return::Err(chart.error());
    out.chart = std::move(chart).value();
    for (unsigned i = 0; i < 2; ++i)
      for (std::size_t side = 0; side < 2; ++side) {
        const auto target = curve->surfaces[side];
        const auto* offset =
            std::get_if<OffsetSurfaceGeometry>(&Object(model, target)->payload);
        if (target == source->surfaces[i] ||
            (offset && offset->surface == source->surfaces[i]))
          out.side[i] = side;
      }
  }
  return Return::Ok(std::move(out));
}
// Blends that this thread is preparing. Damaged files can contain cycles.
struct Pending {
  const Model* model;
  NodeId id;
};
constexpr std::size_t kMaxBlendDepth = 16;
thread_local std::vector<Pending> pending;
Result<BlendPointer> PrepareBlend(const Model& model, NodeId id) {
  using Return = Result<BlendPointer>;
  auto* cache = GeometryCacheAccess::Of(model);
  if (cache)
    if (auto found = cache->FindBlend(id.value))
      return Return::Ok(std::move(found));
  for (const auto& p : pending)
    if (p.model == &model && p.id == id)
      return Return::Err(Invalid("Blend depends on itself"));
  if (pending.size() >= kMaxBlendDepth)
    return Return::Err(
        {ErrorCode::kResourceLimit, 0, "Blend dependency depth limit"});
  pending.push_back({&model, id});
  auto blend = ReadBlend(model, id);
  pending.pop_back();
  if (!blend.ok()) return Return::Err(blend.error());
  auto out = std::make_shared<const Blend>(std::move(blend).value());
  if (cache) cache->InsertBlend(id.value, out);
  return Return::Ok(std::move(out));
}
Result<Ball> At(const Model& model, const Blend& blend, double u) {
  using Return = Result<Ball>;
  const auto spine = SpineAt(model, blend, u);
  if (!spine.ok()) return Return::Err(spine.error());
  Ball out;
  out.center = Read(spine.value().position);
  out.change = Read(spine.value().first_derivative);
  // Up to a terminator, the spine follows only one of the parallel surfaces.
  double near = blend.tolerance;
  if (blend.chart) {
    const auto& t = blend.chart->parameterization.parameters;
    if (u < t.front() || u > t.back()) near = blend.options.chart_tolerance;
  }
  for (unsigned i = 0; i < 2; ++i) {
    const auto& support = blend.support[i];
    auto& contact = out.contact[i];
    if (support.edge) {
      auto on =
          OnEdge(*support.edge, out.center, out.change, blend.range[i], near);
      if (!on.ok()) return Return::Err(on.error());
      contact = on.value();
      continue;
    }
    const auto uv = FootOf(model, support, spine.value().position, near,
                           FootSeed(blend, i, u));
    if (!uv.ok()) return Return::Err(uv.error());
    const SurfaceParameterSeed at{uv.value().u, uv.value().v};
    const auto base = OnSupport(model, support, false, at),
               parallel = OnSupport(model, support, true, at);
    if (!base.ok()) return Return::Err(base.error());
    if (!parallel.ok()) return Return::Err(parallel.error());
    contact.base = base.value();
    contact.parallel = parallel.value();
    const auto normal = UnitSurfaceNormal(base.value(), support.sign < 0);
    if (!normal.ok()) return Return::Err(normal.error());
    contact.normal = Read(normal.value());
    contact.point = Sum(1, out.center, -blend.range[i], contact.normal);
    // The center moves on the parallel surface, the contact on the base.
    const auto a = Read(parallel.value().u_derivative),
               c = Read(parallel.value().v_derivative);
    const auto aa = Dot(a, a), ac = Dot(a, c), cc = Dot(c, c),
               ad = Dot(a, out.change), cd = Dot(c, out.change),
               determinant = aa * cc - ac * ac;
    if (!std::isfinite(determinant) || determinant <= 0)
      return Return::Err(Invalid("Blend center lies on a singular offset"));
    contact.change =
        Sum((ad * cc - cd * ac) / determinant, Read(base.value().u_derivative),
            (cd * aa - ad * ac) / determinant, Read(base.value().v_derivative));
  }
  return Return::Ok(out);
}
// The arc between both contacts, with derivatives by U.
struct Arc {
  Vector x, y, x_change, y_change;
  long double angle = 0, angle_change = 0;
};
Result<Arc> ArcOf(const Blend& blend, const Ball& ball) {
  const auto& first = ball.contact[blend.swapped ? 1 : 0];
  const auto& last = ball.contact[blend.swapped ? 0 : 1];
  const long double r = blend.radius;
  const auto relative = [&](const Vector& p, const Vector& c) {
    return Sum(1 / r, p, -1 / r, c);
  };
  Arc out{};
  out.x = relative(first.point, ball.center);
  out.x_change = relative(first.change, ball.change);
  const auto z = relative(last.point, ball.center),
             z_change = relative(last.change, ball.change);
  const auto cosine = Dot(out.x, z), sine = Length(Cross(out.x, z));
  if (!(sine > 1e-9)) {
    if (!(cosine > 0))
      return Result<Arc>::Err(Invalid("Blend cross section is degenerate"));
    // The blend ends in a point. The limit of the arc moves like a chord.
    out.angle_change = 1;
    out.y = Sum(1, z_change, -1, out.x_change);
    return Result<Arc>::Ok(out);
  }
  out.angle = std::atan2(sine, cosine);
  out.angle_change = -(Dot(out.x_change, z) + Dot(out.x, z_change)) / sine;
  out.y = Sum(1 / sine, z, -cosine / sine, out.x);
  out.y_change = Sum(1 / sine, z_change, -cosine / sine, out.x_change);
  out.y_change = Sum(1, out.y_change, out.angle_change, out.x);
  out.y_change = Sum(1, out.y_change, -out.angle_change * cosine / sine, out.y);
  return Result<Arc>::Ok(out);
}
bool Finite(const SurfaceEvaluation& s) {
  for (const auto& v : {s.position, s.u_derivative, s.v_derivative})
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
      return false;
  return true;
}
// Starting parameters on the spine and its range, if it is bounded.
struct SpineRange {
  std::vector<double> starts;
  std::optional<std::array<double, 2>> range;
};
Result<SpineRange> ReadSpine(const Model& model, const Blend& blend,
                             Vector3 point) {
  using Return = Result<SpineRange>;
  SpineRange out;
  auto id = blend.spine;
  for (unsigned depth = 0; depth < kMaxTrimDepth; ++depth) {
    const auto* object = Object(model, id);
    if (!object) break;
    if (const auto* trim =
            std::get_if<TrimmedCurveGeometry>(&object->payload)) {
      if (!out.range)
        out.range = {std::min(trim->parameter_1, trim->parameter_2),
                     std::max(trim->parameter_1, trim->parameter_2)};
      id = trim->basis_curve;
      continue;
    }
    std::array<double, 2> range{-std::numbers::pi, std::numbers::pi};
    if (const auto* line = std::get_if<LineGeometry>(&object->payload)) {
      const auto d = Read(line->direction);
      out.starts.push_back(static_cast<double>(
          Dot(Sum(1, Read(point), -1, Read(line->origin)), d) / Dot(d, d)));
      return Return::Ok(std::move(out));
    }
    if (std::holds_alternative<IntersectionCurveGeometry>(object->payload)) {
      const auto chart =
          blend.chart ? Result<IntersectionChartEvaluation>::Ok(*blend.chart)
                      : EvaluateIntersectionChart(
                            model, id, blend.options.chart_tolerance,
                            blend.options.solve_tolerance);
      if (!chart.ok()) return Return::Err(chart.error());
      const auto& parameters = chart.value().parameterization.parameters;
      const auto& ends = chart.value().terminators;
      const std::array<double, 2> whole{
          ends[0] ? ends[0]->parameter : parameters.front(),
          ends[1] ? ends[1]->parameter : parameters.back()};
      if (!out.range) out.range = whole;
      constexpr std::size_t kMaxStarts = 4096;
      if (parameters.size() > kMaxStarts)
        return Return::Err({ErrorCode::kResourceLimit, 0,
                            "Blend spine has too many chart points"});
      out.starts = parameters;
      out.starts.insert(out.starts.end(), whole.begin(), whole.end());
      return Return::Ok(std::move(out));
    }
    if (const auto* nurbs = std::get_if<NurbsCurveGeometry>(&object->payload)) {
      const auto domain = NurbsCurveDomain(*nurbs);
      if (!domain.ok()) return Return::Err(domain.error());
      range = domain.value();
      if (!out.range) out.range = range;
    } else if (!std::holds_alternative<CircleGeometry>(object->payload) &&
               !std::holds_alternative<EllipseGeometry>(object->payload)) {
      break;
    }
    if (out.range) range = *out.range;
    constexpr unsigned kStarts = 32;
    for (unsigned i = 0; i <= kStarts; ++i)
      out.starts.push_back(
          std::lerp(range[0], range[1], static_cast<double>(i) / kStarts));
    return Return::Ok(std::move(out));
  }
  return Return::Err(Unsupported("Blend spine is unsupported"));
}
// The spine parameter whose normal plane contains the point.
Result<double> SpineParameter(const Model& model, const Blend& blend,
                              Vector3 point, std::optional<double> seed) {
  using Return = Result<double>;
  const auto p = Read(point);
  const auto spine = ReadSpine(model, blend, point);
  if (!spine.ok()) return Return::Err(spine.error());
  const auto clamp = [&](double u) {
    const auto& range = spine.value().range;
    return range ? std::clamp(u, (*range)[0], (*range)[1]) : u;
  };
  const auto sample = [&](double u) { return SpineAt(model, blend, u); };
  double u = 0;
  if (seed) {
    u = clamp(*seed);
  } else {
    long double closest = -1;
    for (const double start : spine.value().starts) {
      if (clamp(start) != start) continue;
      const auto at = sample(start);
      if (!at.ok()) return Return::Err(at.error());
      const auto distance = Length(Sum(1, p, -1, Read(at.value().position)));
      if (closest >= 0 && distance >= closest) continue;
      closest = distance;
      u = start;
    }
    if (closest < 0) return Return::Err(Invalid("Blend spine has no points"));
  }
  // Secant steps; the first one ignores the curvature of the spine.
  std::optional<std::array<long double, 2>> before;
  constexpr unsigned kSteps = 60;
  for (unsigned step = 0; step < kSteps; ++step) {
    const auto at = sample(u);
    if (!at.ok()) return Return::Err(at.error());
    const auto tangent = Read(at.value().first_derivative);
    const auto speed = Length(tangent);
    if (!(speed > 0)) return Return::Err(Invalid("Blend spine is singular"));
    const auto ahead =
        Dot(Sum(1, p, -1, Read(at.value().position)), tangent) / speed;
    long double slope = -speed;
    if (before && (*before)[0] != u) {
      const auto secant = (ahead - (*before)[1]) / (u - (*before)[0]);
      if (secant < -.05L * speed && secant > -20 * speed) slope = secant;
    }
    before = {u, ahead};
    const double next = clamp(static_cast<double>(u - ahead / slope));
    if (std::abs(ahead) <= blend.options.solve_tolerance || next == u)
      return Return::Ok(u);
    u = next;
  }
  return Return::Err(Invalid("Blend inversion did not converge"));
}
// A line across the boundary curve of a blend, along the normal of the
// supporting surface.
struct BoundLine {
  Vector point, change, direction, direction_change;
};
Result<BoundLine> LineOf(const Blend& blend, const Ball& ball,
                         unsigned boundary) {
  const auto& on = ball.contact[1 - boundary];
  const auto& other = ball.contact[boundary];
  const auto across = Cross(on.change, on.normal);
  const auto length = Length(on.change);
  if (!(length > 0))
    return Result<BoundLine>::Err(Invalid("Blend boundary is singular"));
  // The source defines the surface by f = f0(X + r1 grad f1(X)) - r0. Inside
  // the tangent plane, the derivative of the bracket maps the partials of the
  // supporting surface to those of its parallel surface.
  const auto a = Read(on.base.u_derivative), c = Read(on.base.v_derivative);
  const auto aa = Dot(a, a), ac = Dot(a, c), cc = Dot(c, c),
             ad = Dot(a, across), cd = Dot(c, across),
             determinant = aa * cc - ac * ac;
  const auto moved =
      Sum((ad * cc - cd * ac) / determinant, Read(on.parallel.u_derivative),
          (cd * aa - ad * ac) / determinant, Read(on.parallel.v_derivative));
  const auto increase = Dot(moved, other.normal);
  if (!std::isfinite(increase) || increase == 0)
    return Result<BoundLine>::Err(
        Invalid("Blend boundary direction is unresolved"));
  // The contact is the center moved back by the range along the normal.
  const long double sign = increase < 0 ? -1 : 1,
                    range = blend.range[1 - boundary];
  const Vector zero{};
  BoundLine out{on.point, on.change, Sum(sign, on.normal, 0, zero),
                Sum(sign / range, ball.change, -sign / range, on.change)};
  return Result<BoundLine>::Ok(out);
}
// The radius of the parallel surface at a distance along the natural normal,
// which points to the spine if the arc turns around its direction.
Result<long double> RadiusAt(const Blend& blend, const Ball& ball,
                             const Arc& arc, double distance) {
  if (distance != 0 && arc.angle == 0)
    return Result<long double>::Err(
        Unsupported("Offset of a blend where it ends in a point"));
  const long double sign = Dot(ball.change, Cross(arc.x, arc.y)) > 0 ? -1 : 1,
                    radius = blend.radius + sign * distance;
  if (!(radius > 1e-9 * blend.radius))
    return Result<long double>::Err(
        Unsupported("Offset of a blend reaches its spine"));
  return Result<long double>::Ok(radius);
}
Result<SurfaceEvaluation> EvaluatePrepared(const Model& model,
                                           const Blend& blend, double distance,
                                           double u, double v) {
  using Return = Result<SurfaceEvaluation>;
  const auto ball = At(model, blend, u);
  if (!ball.ok()) return Return::Err(ball.error());
  const auto arc = ArcOf(blend, ball.value());
  if (!arc.ok()) return Return::Err(arc.error());
  const auto& a = arc.value();
  const auto radius = RadiusAt(blend, ball.value(), a, distance);
  if (!radius.ok()) return Return::Err(radius.error());
  const long double r = radius.value(), c = std::cos(v * a.angle),
                    s = std::sin(v * a.angle), turn = v * a.angle_change;
  SurfaceEvaluation out{};
  out.position = Write(Sum(1, ball.value().center, r, Sum(c, a.x, s, a.y)));
  out.v_derivative = Write(Sum(-r * a.angle * s, a.x, r * a.angle * c, a.y));
  const auto change =
      Sum(1, Sum(c, a.x_change, s, a.y_change), turn, Sum(-s, a.x, c, a.y));
  out.u_derivative = Write(Sum(1, ball.value().change, r, change));
  if (!Finite(out)) return Return::Err(Invalid("Blend point is not finite"));
  return Return::Ok(out);
}
Result<double> SeededSpineParameter(const Model& model, const Blend& blend,
                                    Vector3 point,
                                    std::optional<SurfaceParameterSeed> seed) {
  if (seed) {
    auto u = SpineParameter(model, blend, point, seed->u);
    if (u.ok()) return u;
  }
  return SpineParameter(model, blend, point, std::nullopt);
}
Result<SurfaceParameters> Checked(double u, long double v, Vector3 point,
                                  const Vector& found, double tolerance) {
  const auto residual =
      static_cast<double>(Length(Sum(1, Read(point), -1, found)));
  if (!(residual <= tolerance))
    return Result<SurfaceParameters>::Err(Invalid("Point is not on the blend"));
  return Result<SurfaceParameters>::Ok({u, static_cast<double>(v), residual});
}
Result<SurfaceParameters> InvertPrepared(
    const Model& model, const Blend& blend, double distance, Vector3 point,
    double tolerance, std::optional<SurfaceParameterSeed> seed) {
  using Return = Result<SurfaceParameters>;
  const auto u = SeededSpineParameter(model, blend, point, seed);
  if (!u.ok()) return Return::Err(u.error());
  const auto ball = At(model, blend, u.value());
  if (!ball.ok()) return Return::Err(ball.error());
  const auto arc = ArcOf(blend, ball.value());
  if (!arc.ok()) return Return::Err(arc.error());
  const auto& a = arc.value();
  const auto radius = RadiusAt(blend, ball.value(), a, distance);
  if (!radius.ok()) return Return::Err(radius.error());
  const auto d = Sum(1, Read(point), -1, ball.value().center);
  const auto angle = std::atan2(Dot(d, a.y), Dot(d, a.x));
  return Checked(u.value(), a.angle > 0 ? angle / a.angle : 0, point,
                 Sum(1, ball.value().center, radius.value(),
                     Sum(std::cos(angle), a.x, std::sin(angle), a.y)),
                 tolerance);
}
struct Target {
  NodeId blend;
  std::optional<unsigned> boundary;
};
Result<Target> Resolve(const Model& model, NodeId id) {
  const auto* object = Object(model, id);
  if (object)
    if (const auto* bound = std::get_if<BlendBoundGeometry>(&object->payload))
      return Result<Target>::Ok({bound->blend, bound->boundary});
  return Result<Target>::Ok({id, std::nullopt});
}
}  // namespace

Result<SurfaceEvaluation> EvaluateBlend(const Model& model, NodeId surface,
                                        double u, double v, double distance) {
  using Return = Result<SurfaceEvaluation>;
  const auto target = Resolve(model, surface);
  if (!target.ok()) return Return::Err(target.error());
  const auto blend = PrepareBlend(model, target.value().blend);
  if (!blend.ok()) return Return::Err(blend.error());
  if (!target.value().boundary)
    return EvaluatePrepared(model, *blend.value(), distance, u, v);
  const auto ball = At(model, *blend.value(), u);
  if (!ball.ok()) return Return::Err(ball.error());
  const auto line =
      LineOf(*blend.value(), ball.value(), *target.value().boundary);
  if (!line.ok()) return Return::Err(line.error());
  const auto& l = line.value();
  const SurfaceEvaluation out{Write(Sum(1, l.point, v, l.direction)),
                              Write(Sum(1, l.change, v, l.direction_change)),
                              Write(l.direction)};
  if (!Finite(out)) return Return::Err(Invalid("Blend point is not finite"));
  return Return::Ok(out);
}
Result<SurfaceParameters> InvertBlend(const Model& model, NodeId surface,
                                      Vector3 point, double tolerance,
                                      std::optional<SurfaceParameterSeed> seed,
                                      double distance) {
  using Return = Result<SurfaceParameters>;
  if (!std::isfinite(point.x) || !std::isfinite(point.y) ||
      !std::isfinite(point.z) || !std::isfinite(tolerance) || tolerance < 0 ||
      (seed && (!std::isfinite(seed->u) || !std::isfinite(seed->v))))
    return Return::Err({ErrorCode::kInvalidOptions, 0,
                        "Blend inversion requires a finite point, seed and "
                        "nonnegative tolerance"});
  const auto target = Resolve(model, surface);
  if (!target.ok()) return Return::Err(target.error());
  const auto blend = PrepareBlend(model, target.value().blend);
  if (!blend.ok()) return Return::Err(blend.error());
  if (!target.value().boundary)
    return InvertPrepared(model, *blend.value(), distance, point, tolerance,
                          seed);
  const auto u = SeededSpineParameter(model, *blend.value(), point, seed);
  if (!u.ok()) return Return::Err(u.error());
  const auto ball = At(model, *blend.value(), u.value());
  if (!ball.ok()) return Return::Err(ball.error());
  const auto line =
      LineOf(*blend.value(), ball.value(), *target.value().boundary);
  if (!line.ok()) return Return::Err(line.error());
  const auto& l = line.value();
  const auto v = Dot(Sum(1, Read(point), -1, l.point), l.direction);
  return Checked(u.value(), v, point, Sum(1, l.point, v, l.direction),
                 tolerance);
}
}  // namespace openparasolid::internal
