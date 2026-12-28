// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "implicit_section.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <utility>

#include "openparasolid/evaluate.h"
#include "spun_ellipse.h"
#include "spun_sphere.h"
#include "spun_torus.h"
#include "sweep_bounds.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
using Polynomial = std::vector<b::Interval>;
using Cubic = std::array<Vector3, 4>;
ParseError Unsupported(const char* text) {
  return {ErrorCode::kUnsupportedFormat, 0, text};
}
const GeometryObject* Geometry(const Model& model, NodeId id) {
  const auto* node = model.FindNode(id);
  return node && node->geometry ? &model.geometry()[*node->geometry] : nullptr;
}
Vector3 Sub(Vector3 a, Vector3 c) { return {a.x - c.x, a.y - c.y, a.z - c.z}; }
Vector3 Add(Vector3 a, Vector3 c) { return {a.x + c.x, a.y + c.y, a.z + c.z}; }
Vector3 Scale(Vector3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double Dot(Vector3 a, Vector3 c) { return a.x * c.x + a.y * c.y + a.z * c.z; }
Vector3 Cross(Vector3 a, Vector3 c) {
  return {a.y * c.z - a.z * c.y, a.z * c.x - a.x * c.z, a.x * c.y - a.y * c.x};
}
double Length(Vector3 a) { return std::hypot(a.x, a.y, a.z); }
struct Supports {
  const PlaneGeometry* plane = nullptr;
  const GeometryObject* curved = nullptr;
};
Supports Read(const Model& model, const GeometryObject& source) {
  Supports out;
  const auto* c = std::get_if<IntersectionCurveGeometry>(&source.payload);
  if (!c) return out;
  for (auto id : c->surfaces) {
    const auto* g = Geometry(model, id);
    if (!g) continue;
    if (const auto* p = std::get_if<PlaneGeometry>(&g->payload))
      out.plane = p;
    else
      out.curved = g;
  }
  return out;
}
unsigned Choose(unsigned n, unsigned k) {
  unsigned result = 1;
  for (unsigned i = 1; i <= k; ++i) result = result * (n + 1 - i) / i;
  return result;
}
Polynomial Product(const Polynomial& a, const Polynomial& c) {
  const auto p = static_cast<unsigned>(a.size() - 1);
  const auto q = static_cast<unsigned>(c.size() - 1);
  Polynomial result(p + q + 1);
  for (unsigned i = 0; i <= p; ++i)
    for (unsigned j = 0; j <= q; ++j) {
      const auto factor = b::Div(b::Exact(Choose(p, i) * Choose(q, j)),
                                 b::Exact(Choose(p + q, i + j)));
      result[i + j] = b::Add(result[i + j], b::Mul(factor, b::Mul(a[i], c[j])));
    }
  return result;
}
Polynomial Sum(Polynomial a, const Polynomial& c, bool subtract = false) {
  for (std::size_t i = 0; i < a.size(); ++i)
    a[i] = subtract ? b::Sub(a[i], c[i]) : b::Add(a[i], c[i]);
  return a;
}
Polynomial Multiply(Polynomial a, b::Interval factor) {
  for (auto& x : a) x = b::Mul(x, factor);
  return a;
}
Polynomial Offset(Polynomial a, b::Interval shift) {
  for (auto& x : a) x = b::Add(x, shift);
  return a;
}
struct Implicit {
  Vector3 origin, x, y, z;
  double radius = 0, major = 0, slope = 0;
  // Elliptic rings: scale of the axial coordinate and squared distance between
  // the axis and the generator's plane.
  double stretch = 1;
  b::Interval offset2{};
  bool torus = false, plane = false, sphere = false;
  // Implicit function along the cubic, zero on the surface.
  Polynomial Value(const Cubic& controls) const {
    const auto c = Coordinates(controls, {});
    if (plane) return Product(c[2], Polynomial(4, b::Exact(1)));
    if (!sphere) return Residual(controls, {});
    return Offset(Sum(Sum(Product(c[0], c[0]), Product(c[1], c[1])),
                      Product(c[2], c[2])),
                  b::Mul(b::Exact(-radius), b::Exact(radius)));
  }
  // Derivatives along the directions for all points of the cubic's hull,
  // widened by the tube in every direction.
  std::array<b::Interval, 2> Derivatives(
      const Cubic& controls, const std::array<Vector3, 2>& directions,
      double tube) const {
    const auto c = Coordinates(controls, {});
    std::array<b::Interval, 3> h{};
    const std::array<Vector3, 3> axes{x, y, z};
    for (unsigned k = 0; k < 3; ++k) {
      h[k] = {b::kInfinity, -b::kInfinity};
      for (auto value : c[k]) {
        h[k].low = std::min(h[k].low, value.low);
        h[k].high = std::max(h[k].high, value.high);
      }
      for (const auto direction : directions)
        h[k] = b::Add(h[k], b::Mul(b::Mul(b::Exact(k == 2 ? stretch : 1),
                                          b::Dot(b::Vec(axes[k]),
                                                 b::Vec(direction))),
                                   b::Enclose(-tube, tube)));
    }
    b::Vector gradient{};
    if (plane) {
      gradient[2] = b::Exact(1);
    } else if (torus) {
      auto sum = b::Sub(b::Mul(b::Exact(major), b::Exact(major)),
                        b::Mul(b::Exact(radius), b::Exact(radius)));
      sum = b::Sub(sum, offset2);
      for (auto v : h) sum = b::Add(sum, b::Mul(v, v));
      const auto radial =
          b::Sub(sum, b::Mul(b::Exact(2),
                             b::Mul(b::Exact(major), b::Exact(major))));
      gradient = {b::Mul(b::Exact(4), b::Mul(h[0], radial)),
                  b::Mul(b::Exact(4), b::Mul(h[1], radial)),
                  b::Mul(b::Exact(4), b::Mul(b::Exact(stretch),
                                             b::Mul(h[2], sum)))};
    } else {
      for (unsigned k = 0; k < 3; ++k) gradient[k] = b::Mul(b::Exact(2), h[k]);
      if (!sphere) {
        const auto r =
            b::Add(b::Exact(radius), b::Mul(b::Exact(slope), h[2]));
        // The other nappe of a cone belongs to a different surface sheet.
        if (r.low <= 0) return {b::Unbounded(), b::Unbounded()};
        gradient[2] = b::Mul(b::Exact(-2), b::Mul(b::Exact(slope), r));
      }
    }
    std::array<b::Interval, 2> out{};
    for (unsigned j = 0; j < 2; ++j)
      for (unsigned k = 0; k < 3; ++k)
        out[j] = b::Add(out[j],
                        b::Mul(gradient[k], b::Dot(b::Vec(axes[k]),
                                                   b::Vec(directions[j]))));
    return out;
  }
  std::array<Polynomial, 3> Coordinates(const Cubic& controls,
                                        Vector3 offset) const {
    std::array<Polynomial, 3> out;
    const std::array<Vector3, 3> axes{x, y, z};
    for (unsigned k = 0; k < 3; ++k)
      for (auto p : controls) {
        auto delta = b::Diff(p, origin);
        for (unsigned j = 0; j < 3; ++j)
          delta[j] = b::Add(delta[j], b::Vec(offset)[j]);
        out[k].push_back(b::Mul(b::Exact(k == 2 ? stretch : 1),
                                b::Dot(delta, b::Vec(axes[k]))));
      }
    return out;
  }
  Polynomial Residual(const Cubic& controls, Vector3 offset) const {
    const auto c = Coordinates(controls, offset);
    auto radial = Sum(Product(c[0], c[0]), Product(c[1], c[1]));
    if (!torus) {
      const auto r = Offset(Multiply(c[2], b::Exact(slope)), b::Exact(radius));
      return Sum(radial, Product(r, r), true);
    }
    radial = Offset(std::move(radial), b::Mul(b::Exact(-1), offset2));
    const auto sum = Offset(Sum(radial, Product(c[2], c[2])),
                            b::Sub(b::Mul(b::Exact(major), b::Exact(major)),
                                   b::Mul(b::Exact(radius), b::Exact(radius))));
    // Elevate radial degree six to twelve by multiplication with one.
    return Sum(
        Product(sum, sum),
        Multiply(Product(radial, Polynomial(7, b::Exact(1))),
                 b::Mul(b::Exact(4), b::Mul(b::Exact(major), b::Exact(major)))),
        true);
  }
  b::Interval TransverseDerivative(const Cubic& controls, Vector3 transverse,
                                   double tube) const {
    const auto c = Coordinates(controls, {});
    const std::array<Vector3, 3> axes{x, y, z};
    std::array<b::Interval, 3> hull{}, direction{};
    for (unsigned k = 0; k < 3; ++k) {
      hull[k] = {b::kInfinity, -b::kInfinity};
      for (auto value : c[k]) {
        hull[k].low = std::min(hull[k].low, value.low);
        hull[k].high = std::max(hull[k].high, value.high);
      }
      direction[k] = b::Mul(b::Exact(k == 2 ? stretch : 1),
                            b::Dot(b::Vec(axes[k]), b::Vec(transverse)));
      hull[k] = b::Add(hull[k], b::Mul(direction[k], b::Enclose(-tube, tube)));
    }
    auto derivative =
        b::Add(b::Mul(hull[0], direction[0]), b::Mul(hull[1], direction[1]));
    if (!torus) {
      const auto r = b::Add(b::Exact(radius), b::Mul(b::Exact(slope), hull[2]));
      if (r.low <= 0) return b::Unbounded();
      return b::Mul(
          b::Exact(2),
          b::Sub(derivative, b::Mul(b::Mul(r, b::Exact(slope)), direction[2])));
    }
    auto sum = b::Sub(b::Mul(b::Exact(major), b::Exact(major)),
                      b::Mul(b::Exact(radius), b::Exact(radius)));
    sum = b::Sub(sum, offset2);
    for (auto h : hull) sum = b::Add(sum, b::Mul(h, h));
    return b::Mul(
        b::Exact(4),
        b::Sub(b::Mul(sum, b::Add(derivative, b::Mul(hull[2], direction[2]))),
               b::Mul(b::Mul(b::Exact(2),
                             b::Mul(b::Exact(major), b::Exact(major))),
                      derivative)));
  }
};
Result<Implicit> ReadImplicit(const Model& model, const GeometryObject& source,
                              double tolerance) {
  Implicit out;
  if (const auto* cone = std::get_if<ConeGeometry>(&source.payload)) {
    if (cone->cos_half_angle <= 0)
      return Result<Implicit>::Err(
          Unsupported("Implicit section cone is degenerate"));
    out.origin = cone->origin;
    out.x = cone->x_axis;
    out.z = cone->axis;
    out.radius = cone->radius;
    out.slope = cone->sin_half_angle / cone->cos_half_angle;
  } else if (const auto* cylinder =
                 std::get_if<CylinderGeometry>(&source.payload)) {
    out.origin = cylinder->origin;
    out.x = cylinder->x_axis;
    out.z = cylinder->axis;
    out.radius = cylinder->radius;
  } else if (const auto* plane = std::get_if<PlaneGeometry>(&source.payload)) {
    out.plane = true;
    out.origin = plane->origin;
    out.x = plane->x_axis;
    out.z = plane->normal;
  } else if (const auto* sphere =
                 std::get_if<SphereGeometry>(&source.payload)) {
    out.sphere = true;
    out.origin = sphere->center;
    out.x = sphere->x_axis;
    out.z = sphere->axis;
    out.radius = sphere->radius;
  } else {
    TorusGeometry torus;
    if (const auto* t = std::get_if<TorusGeometry>(&source.payload))
      torus = *t;
    else if (const auto* s =
                 std::get_if<SpunSurfaceGeometry>(&source.payload)) {
      const auto* p = Geometry(model, s->profile);
      const auto* circle =
          p ? std::get_if<CircleGeometry>(&p->payload) : nullptr;
      const auto* ellipse =
          p ? std::get_if<EllipseGeometry>(&p->payload) : nullptr;
      if (ellipse) {
        const auto ring = RecognizeSpunEllipse(*s, *ellipse, tolerance / 32);
        if (!ring.ok()) return Result<Implicit>::Err(ring.error());
        torus = ring.value().torus;
        out.stretch = torus.minor_radius / ring.value().axial_radius;
        out.offset2 = b::Mul(b::Exact(ring.value().plane_offset),
                             b::Exact(ring.value().plane_offset));
      } else if (circle) {
        const auto spherical =
            RecognizeSpunSphere(*s, *circle, tolerance / 32);
        if (spherical.ok()) {
          GeometryObject equivalent = source;
          equivalent.payload = spherical.value().geometry;
          return ReadImplicit(model, equivalent, tolerance);
        }
        const auto recognized =
            RecognizeSpunTorus(*s, *circle, tolerance / 32);
        if (!recognized.ok()) return Result<Implicit>::Err(recognized.error());
        torus = recognized.value().geometry;
      } else {
        return Result<Implicit>::Err(
            Unsupported("Implicit section spun profile is not a conic"));
      }
    } else
      return Result<Implicit>::Err(
          Unsupported("Implicit section support is unsupported"));
    if (torus.minor_radius <= tolerance ||
        torus.major_radius <= torus.minor_radius + tolerance)
      return Result<Implicit>::Err(
          Unsupported("Implicit section needs a regular ring torus"));
    out.torus = true;
    out.origin = torus.center;
    out.x = torus.x_axis;
    out.z = torus.axis;
    out.radius = torus.minor_radius;
    out.major = torus.major_radius;
  }
  out.y = Cross(out.z, out.x);
  if (!std::isfinite(out.radius) || !std::isfinite(out.major) ||
      !std::isfinite(Length(out.origin)) || !std::isfinite(Length(out.x)) ||
      !std::isfinite(Length(out.z)) || !std::isfinite(out.slope) ||
      std::abs(Length(out.x) - 1) > 1e-13 ||
      std::abs(Length(out.z) - 1) > 1e-13 ||
      std::abs(Dot(out.x, out.z)) > 1e-13)
    return Result<Implicit>::Err(
        Unsupported("Implicit section frame is not orthonormal"));
  return Result<Implicit>::Ok(out);
}
bool Certified(const Implicit& implicit, const Cubic& p, Vector3 normal,
               double tube, uint64_t& checks) {
  constexpr uint64_t kPolynomialWork = 4096;
  if (!b::Spend(checks, kPolynomialWork)) return false;
  const auto chord = Sub(p[3], p[0]);
  const double length = Length(chord);
  auto transverse = Cross(normal, chord);
  const double scale = Length(transverse);
  if (!std::isfinite(length) || length <= 2 * tube || scale <= 0) return false;
  transverse = Scale(transverse, 1 / scale);
  // Each section is a regular graph over its chord; two opposite implicit
  // signs and a nonzero transverse derivative enclose its unique zero trace.
  for (unsigned i = 0; i < 3; ++i)
    if (b::Dot(b::Diff(p[i + 1], p[i]), b::Vec(chord)).low <= 0) return false;
  const auto derivative = implicit.TransverseDerivative(p, transverse, tube);
  if (!b::Valid(derivative) || (derivative.low <= 0 && derivative.high >= 0))
    return false;
  const bool positive = derivative.low > 0;
  for (int side : {-1, 1}) {
    const auto residual = implicit.Residual(p, Scale(transverse, side * tube));
    for (auto value : residual) {
      if (!b::Valid(value)) return false;
      if ((side > 0) == positive ? value.low <= 0 : value.high >= 0)
        return false;
    }
  }
  return true;
}
// Files can store the same plane twice with different origins, for the face and
// for the intersection.
bool SameSupport(const Model& model, NodeId face, NodeId curve,
                 double tolerance) {
  if (face == curve) return true;
  const auto *f = Geometry(model, face), *c = Geometry(model, curve);
  const auto* p = f ? std::get_if<PlaneGeometry>(&f->payload) : nullptr;
  const auto* q = c ? std::get_if<PlaneGeometry>(&c->payload) : nullptr;
  if (!p || !q) return false;
  const auto &n = p->normal, &m = q->normal;
  const Vector3 d{q->origin.x - p->origin.x, q->origin.y - p->origin.y,
                  q->origin.z - p->origin.z};
  constexpr double kRounding = 1e-15;
  return std::abs(n.x - m.x) <= kRounding && std::abs(n.y - m.y) <= kRounding &&
         std::abs(n.z - m.z) <= kRounding &&
         std::abs(d.x * n.x + d.y * n.y + d.z * n.z) <= tolerance;
}
}  // namespace
bool IsImplicitPlaneSection(const Model& model, const GeometryObject& curve) {
  const auto* intersection =
      std::get_if<IntersectionCurveGeometry>(&curve.payload);
  if (!intersection || intersection->start.type != 'L' ||
      intersection->end.type != 'L')
    return false;
  const auto s = Read(model, curve);
  return s.plane && s.curved &&
         (std::holds_alternative<ConeGeometry>(s.curved->payload) ||
          std::holds_alternative<TorusGeometry>(s.curved->payload) ||
          std::holds_alternative<SpunSurfaceGeometry>(s.curved->payload));
}
Result<IntersectionCurveRecovery> RecoverImplicitPlaneSection(
    const Model& model, const GeometryObject& source,
    std::span<const BoundFinGeometry* const> uses, double tolerance,
    uint64_t& checks) {
  using Return = Result<IntersectionCurveRecovery>;
  if (uses.size() != 2 || !uses[0] || !uses[1] || !uses[0]->intersection ||
      !uses[1]->intersection || uses[0]->curve != source.source ||
      uses[1]->curve != source.source || uses[0]->use.fin_curve.value ||
      uses[1]->use.fin_curve.value || uses[0]->use.edge != uses[1]->use.edge ||
      uses[0]->use.sense == uses[1]->use.sense ||
      uses[0]->start != uses[1]->end || uses[0]->end != uses[1]->start ||
      uses[0]->use.start_vertex != uses[1]->use.end_vertex ||
      uses[0]->use.end_vertex != uses[1]->use.start_vertex ||
      !uses[0]->use.start_vertex.value || !uses[0]->use.end_vertex.value ||
      uses[0]->use.start_vertex == uses[0]->use.end_vertex ||
      uses[0]->use.fin == uses[1]->use.fin || !uses[0]->use.edge.value ||
      (uses[0]->use.sense != TopologySense::kForward &&
       uses[0]->use.sense != TopologySense::kReverse) ||
      (uses[1]->use.sense != TopologySense::kForward &&
       uses[1]->use.sense != TopologySense::kReverse) ||
      uses[0]->intersection->solve_tolerance !=
          uses[1]->intersection->solve_tolerance ||
      uses[0]->intersection->chart_tolerance !=
          uses[1]->intersection->chart_tolerance)
    return Return::Err(Unsupported(
        "Implicit section requires paired accurate vertex-bounded fins"));
  if (!std::isfinite(tolerance) || tolerance <= 0 ||
      !std::isfinite(uses[0]->intersection->solve_tolerance) ||
      uses[0]->intersection->solve_tolerance <= 0 ||
      uses[0]->intersection->solve_tolerance > tolerance / 16)
    return Return::Err(
        Unsupported("Implicit section solver goal exceeds the fitting budget"));
  const auto supports = Read(model, source);
  if (!supports.plane || !supports.curved)
    return Return::Err(Unsupported("Implicit section requires a plane"));
  const auto implicit = ReadImplicit(model, *supports.curved, tolerance);
  if (!implicit.ok()) return Return::Err(implicit.error());
  const auto& intersection =
      std::get<IntersectionCurveGeometry>(source.payload);
  if (intersection.start.type != 'L' || intersection.end.type != 'L')
    return Return::Err(
        Unsupported("Implicit section requires an open limited chart"));
  const auto same = [&](unsigned use, unsigned side) {
    return SameSupport(model, uses[use]->surface, intersection.surfaces[side],
                       uses[0]->intersection->solve_tolerance);
  };
  if (!(same(0, 0) && same(1, 1)) && !(same(0, 1) && same(1, 0)))
    return Return::Err(Unsupported("Implicit section support uses disagree"));
  const auto chart = EvaluateIntersectionChart(
      model, source.source, uses[0]->intersection->chart_tolerance,
      uses[0]->intersection->solve_tolerance);
  if (!chart.ok()) return Return::Err(chart.error());
  const double first = std::min(uses[0]->start, uses[0]->end),
               last = std::max(uses[0]->start, uses[0]->end);
  if (!(first < last) ||
      first < chart.value().parameterization.parameters.front() ||
      last > chart.value().parameterization.parameters.back())
    return Return::Err(Unsupported("Implicit section trim leaves its chart"));
  const auto normal = supports.plane->normal;
  if (!std::isfinite(Length(normal)) || std::abs(Length(normal) - 1) > 1e-13)
    return Return::Err(Unsupported("Implicit section plane frame is invalid"));
  const auto sample = [&](double parameter) -> Result<CurveEvaluation> {
    if (!b::Spend(checks, 128))
      return Result<CurveEvaluation>::Err(
          {ErrorCode::kResourceLimit, 0,
           "Implicit section work budget exhausted"});
    auto value = EvaluateIntersectionCurve(model, source.source, parameter,
                                           *uses[0]->intersection);
    if (!value.ok()) return value;
    auto result = value.value();
    const auto offset =
        Dot(Sub(result.position, supports.plane->origin), normal);
    if (std::abs(offset) > tolerance / 16)
      return Result<CurveEvaluation>::Err(
          Unsupported("Implicit section sample leaves its plane budget"));
    result.position = Sub(result.position, Scale(normal, offset));
    result.first_derivative =
        Sub(result.first_derivative,
            Scale(normal, Dot(result.first_derivative, normal)));
    return Result<CurveEvaluation>::Ok(result);
  };
  struct Piece {
    double a, b;
    CurveEvaluation left, right;
    unsigned depth;
  };
  std::vector<double> knots{first};
  for (double t : chart.value().parameterization.parameters)
    if (t > first && t < last) knots.push_back(t);
  knots.push_back(last);
  NurbsCurveGeometry curve;
  curve.axis.degree = 3;
  curve.controls.dimension = 3;
  const auto append = [&](Vector3 p) {
    curve.controls.values.insert(curve.controls.values.end(), {p.x, p.y, p.z});
  };
  curve.axis.knots.push_back(first);
  curve.axis.multiplicities.push_back(4);
  for (std::size_t i = 1; i < knots.size(); ++i) {
    const auto a = sample(knots[i - 1]), c = sample(knots[i]);
    if (!a.ok()) return Return::Err(a.error());
    if (!c.ok()) return Return::Err(c.error());
    std::vector<Piece> pending{
        {knots[i - 1], knots[i], a.value(), c.value(), 0}};
    if (i == 1) append(a.value().position);
    while (!pending.empty()) {
      const auto part = pending.back();
      pending.pop_back();
      const double h = (part.b - part.a) / 3;
      const Cubic p{
          part.left.position,
          Add(part.left.position, Scale(part.left.first_derivative, h)),
          Sub(part.right.position, Scale(part.right.first_derivative, h)),
          part.right.position};
      if (Certified(implicit.value(), p, normal, tolerance / 4, checks)) {
        if (curve.controls.values.size() > 300000)
          return Return::Err({ErrorCode::kResourceLimit, 0,
                              "Implicit section control limit exceeded"});
        append(p[1]);
        append(p[2]);
        append(p[3]);
        curve.axis.knots.push_back(part.b);
        curve.axis.multiplicities.push_back(3);
        continue;
      }
      if (checks < 4096)
        return Return::Err({ErrorCode::kResourceLimit, 0,
                            "Implicit section certificate budget exhausted"});
      const double mid = std::midpoint(part.a, part.b);
      if (part.depth >= 20 || mid == part.a || mid == part.b)
        return Return::Err(Unsupported(
            "Implicit section has no certified regular cubic approximation"));
      const auto center = sample(mid);
      if (!center.ok()) return Return::Err(center.error());
      pending.push_back(
          {mid, part.b, center.value(), part.right, part.depth + 1});
      pending.push_back(
          {part.a, mid, part.left, center.value(), part.depth + 1});
    }
  }
  curve.axis.multiplicities.back() = 4;
  curve.axis.control_count =
      static_cast<uint32_t>(curve.controls.values.size() / 3);
  IntersectionCurveRecovery result{uses[0]->use.edge, std::move(curve), {}};
  for (const auto* use : uses)
    result.uses.push_back({use->use.fin, use->start, use->end});
  return Return::Ok(std::move(result));
}
namespace {
bool IsImplicitSupport(const Model& model, NodeId id) {
  const auto* g = Geometry(model, id);
  return g && (std::holds_alternative<PlaneGeometry>(g->payload) ||
               std::holds_alternative<CylinderGeometry>(g->payload) ||
               std::holds_alternative<ConeGeometry>(g->payload) ||
               std::holds_alternative<SphereGeometry>(g->payload) ||
               std::holds_alternative<TorusGeometry>(g->payload) ||
               std::holds_alternative<SpunSurfaceGeometry>(g->payload));
}
// Files can store equal surfaces twice, one for the face and one for the
// intersection. Only the kinds are compared here: the face boundary checks prove
// that the recovered curve lies on the surface of the face.
bool SameSupport(const Model& model, NodeId a, NodeId c) {
  if (a == c) return true;
  const auto *x = Geometry(model, a), *y = Geometry(model, c);
  return x && y && x->payload.index() == y->payload.index();
}
// Largest absolute value of the polynomial, raised to the common degree.
long double Bound(const Polynomial& p) {
  long double out = 0;
  for (auto v : p) {
    if (!b::Valid(v)) return b::kInfinity;
    out = std::max({out, std::abs(v.low), std::abs(v.high)});
  }
  return out;
}
// Krawczyk test for (F1,F2)=0 in the cross-section square |u|,|v|<=tube around
// every point of the cubic. The image of the square under the preconditioned
// Newton step lies strictly inside it, so each square has exactly one zero.
bool CertifiedPair(const std::array<Implicit, 2>& f, const Cubic& p,
                   double tube, uint64_t& checks) {
  constexpr uint64_t kPairWork = 4096;
  if (!b::Spend(checks, kPairWork)) return false;
  const auto chord = Sub(p[3], p[0]);
  const double length = Length(chord);
  if (!std::isfinite(length) || length <= 0) return false;
  for (unsigned i = 0; i < 3; ++i)
    if (b::Dot(b::Diff(p[i + 1], p[i]), b::Vec(chord)).low <= 0) return false;
  const auto t = Scale(chord, 1 / length);
  const auto a = std::abs(t.x) < .6   ? Vector3{1, 0, 0}
                 : std::abs(t.y) < .6 ? Vector3{0, 1, 0}
                                      : Vector3{0, 0, 1};
  auto e1 = Cross(t, a);
  e1 = Scale(e1, 1 / Length(e1));
  const std::array<Vector3, 2> e{e1, Cross(t, e1)};
  const std::array<std::array<b::Interval, 2>, 2> j{
      f[0].Derivatives(p, e, tube), f[1].Derivatives(p, e, tube)};
  std::array<std::array<long double, 2>, 2> m{};
  for (unsigned r = 0; r < 2; ++r)
    for (unsigned c = 0; c < 2; ++c) {
      if (!b::Valid(j[r][c])) return false;
      m[r][c] = std::midpoint(j[r][c].low, j[r][c].high);
    }
  const auto determinant = m[0][0] * m[1][1] - m[0][1] * m[1][0];
  if (!std::isfinite(determinant) || determinant == 0) return false;
  const std::array<std::array<long double, 2>, 2> inverse{
      {{m[1][1] / determinant, -m[0][1] / determinant},
       {-m[1][0] / determinant, m[0][0] / determinant}}};
  const std::array<long double, 2> residual{Bound(f[0].Value(p)),
                                            Bound(f[1].Value(p))};
  for (unsigned r = 0; r < 2; ++r) {
    b::Interval radius{};
    for (unsigned c = 0; c < 2; ++c) {
      const auto product = b::Add(b::Mul(b::Exact(inverse[r][0]), j[0][c]),
                                  b::Mul(b::Exact(inverse[r][1]), j[1][c]));
      const auto error = b::Sub(b::Exact(r == c ? 1 : 0), product);
      if (!b::Valid(error)) return false;
      radius = b::Add(
          radius, b::Mul(b::Exact(std::max(std::abs(error.low),
                                           std::abs(error.high))),
                         b::Exact(tube)));
      radius = b::Add(radius, b::Mul(b::Exact(std::abs(inverse[r][c])),
                                     b::Exact(residual[c])));
    }
    if (!b::Valid(radius) || radius.high >= tube) return false;
  }
  return true;
}
}  // namespace
bool IsImplicitIntersection(const Model& model, const GeometryObject& curve) {
  const auto* c = std::get_if<IntersectionCurveGeometry>(&curve.payload);
  if (!c || !IsImplicitSupport(model, c->surfaces[0]) ||
      !IsImplicitSupport(model, c->surfaces[1]))
    return false;
  const auto plane = [&](NodeId id) {
    return std::holds_alternative<PlaneGeometry>(Geometry(model, id)->payload);
  };
  if (plane(c->surfaces[0]) && plane(c->surfaces[1])) return false;
  return (c->start.type == 'L' && c->end.type == 'L') ||
         (c->start.type == 'H' && c->end.type == 'H');
}
Result<IntersectionCurveRecovery> RecoverImplicitIntersection(
    const Model& model, const GeometryObject& source,
    std::span<const BoundFinGeometry* const> uses, double tolerance,
    uint64_t& checks) {
  using Return = Result<IntersectionCurveRecovery>;
  if (uses.size() != 2 || !uses[0] || !uses[1] || !uses[0]->intersection ||
      !uses[1]->intersection || uses[0]->curve != source.source ||
      uses[1]->curve != source.source || uses[0]->use.fin_curve.value ||
      uses[1]->use.fin_curve.value || uses[0]->use.edge != uses[1]->use.edge ||
      !uses[0]->use.edge.value || uses[0]->use.fin == uses[1]->use.fin ||
      uses[0]->use.sense == uses[1]->use.sense ||
      uses[0]->start != uses[1]->end || uses[0]->end != uses[1]->start ||
      uses[0]->use.start_vertex != uses[1]->use.end_vertex ||
      uses[0]->use.end_vertex != uses[1]->use.start_vertex ||
      uses[0]->intersection->solve_tolerance !=
          uses[1]->intersection->solve_tolerance ||
      uses[0]->intersection->chart_tolerance !=
          uses[1]->intersection->chart_tolerance)
    return Return::Err(
        Unsupported("Surface intersection requires paired accurate fins"));
  const auto options = *uses[0]->intersection;
  if (!std::isfinite(tolerance) || tolerance <= 0 ||
      !std::isfinite(options.solve_tolerance) || options.solve_tolerance <= 0 ||
      options.solve_tolerance > tolerance / 16)
    return Return::Err(Unsupported(
        "Surface intersection solver goal exceeds the fitting budget"));
  if (!IsImplicitIntersection(model, source))
    return Return::Err(
        Unsupported("Surface intersection supports or limits are unsupported"));
  const auto& intersection =
      std::get<IntersectionCurveGeometry>(source.payload);
  if (!((SameSupport(model, uses[0]->surface, intersection.surfaces[0]) &&
         SameSupport(model, uses[1]->surface, intersection.surfaces[1])) ||
        (SameSupport(model, uses[0]->surface, intersection.surfaces[1]) &&
         SameSupport(model, uses[1]->surface, intersection.surfaces[0]))))
    return Return::Err(Unsupported("Surface intersection face uses disagree"));
  std::array<Implicit, 2> supports;
  for (unsigned i = 0; i < 2; ++i) {
    const auto support = ReadImplicit(
        model, *Geometry(model, intersection.surfaces[i]), tolerance);
    if (!support.ok()) return Return::Err(support.error());
    supports[i] = support.value();
  }
  const auto chart = EvaluateIntersectionChart(
      model, source.source, options.chart_tolerance, options.solve_tolerance);
  if (!chart.ok()) return Return::Err(chart.error());
  const auto& parameters = chart.value().parameterization.parameters;
  const double first = std::min(uses[0]->start, uses[0]->end),
               last = std::max(uses[0]->start, uses[0]->end);
  const bool ring = uses[0]->use.start_vertex == uses[0]->use.end_vertex;
  // Edges on closed curves may continue behind the help point.
  const double period = intersection.start.type == 'H'
                            ? parameters.back() - parameters.front()
                            : 0;
  if (!(first < last) || first < parameters.front() ||
      last > parameters.back() + period ||
      (period > 0 && last - first > period) ||
      (ring && (intersection.start.type != 'H' || first != parameters.front() ||
                last != parameters.back())))
    return Return::Err(
        Unsupported("Surface intersection trim leaves its chart"));
  const auto sample = [&](double parameter) -> Result<CurveEvaluation> {
    if (!b::Spend(checks, 128))
      return Result<CurveEvaluation>::Err(
          {ErrorCode::kResourceLimit, 0,
           "Surface intersection work budget exhausted"});
    return EvaluateIntersectionCurve(model, source.source, parameter, options);
  };
  struct Piece {
    double a, b;
    CurveEvaluation left, right;
    unsigned depth;
  };
  std::vector<double> knots{first};
  for (double t : parameters)
    if (t > first && t < last) knots.push_back(t);
  if (last > parameters.back())
    for (std::size_t i = 1; i < parameters.size(); ++i)
      if (parameters[i] + period < last)
        knots.push_back(parameters[i] + period);
  knots.push_back(last);
  NurbsCurveGeometry curve;
  curve.axis.degree = 3;
  curve.axis.knots.push_back(first);
  curve.axis.multiplicities.push_back(4);
  curve.controls.dimension = 3;
  auto& values = curve.controls.values;
  const auto append = [&](Vector3 p) {
    values.insert(values.end(), {p.x, p.y, p.z});
  };
  auto left = sample(first);
  if (!left.ok()) return Return::Err(left.error());
  append(left.value().position);
  for (std::size_t i = 1; i < knots.size(); ++i) {
    auto right = sample(knots[i]);
    if (!right.ok()) return Return::Err(right.error());
    if (ring && i + 1 == knots.size()) {
      // Both chart ends are the same help point, stored with a small gap.
      // Close the ring before the last spans are certified.
      const Vector3 start{values[0], values[1], values[2]};
      auto closed = right.value();
      if (Length(Sub(closed.position, start)) > tolerance / 4)
        return Return::Err(
            Unsupported("Surface intersection ring does not close"));
      closed.position = start;
      right = Result<CurveEvaluation>::Ok(closed);
    }
    std::vector<Piece> pending{
        {knots[i - 1], knots[i], left.value(), right.value(), 0}};
    left = right;
    while (!pending.empty()) {
      const auto part = pending.back();
      pending.pop_back();
      const double h = (part.b - part.a) / 3;
      const Cubic p{
          part.left.position,
          Add(part.left.position, Scale(part.left.first_derivative, h)),
          Sub(part.right.position, Scale(part.right.first_derivative, h)),
          part.right.position};
      if (CertifiedPair(supports, p, tolerance / 4, checks)) {
        if (values.size() > 300000)
          return Return::Err({ErrorCode::kResourceLimit, 0,
                              "Surface intersection control limit exceeded"});
        append(p[1]);
        append(p[2]);
        append(p[3]);
        curve.axis.knots.push_back(part.b);
        curve.axis.multiplicities.push_back(3);
        continue;
      }
      if (checks < 4096)
        return Return::Err(
            {ErrorCode::kResourceLimit, 0,
             "Surface intersection certificate budget exhausted"});
      const double mid = std::midpoint(part.a, part.b);
      if (part.depth >= 20 || mid == part.a || mid == part.b)
        return Return::Err(Unsupported(
            "Surface intersection has no certified cubic approximation"));
      const auto center = sample(mid);
      if (!center.ok()) return Return::Err(center.error());
      pending.push_back(
          {mid, part.b, center.value(), part.right, part.depth + 1});
      pending.push_back(
          {part.a, mid, part.left, center.value(), part.depth + 1});
    }
  }
  curve.axis.multiplicities.back() = 4;
  curve.axis.control_count = static_cast<uint32_t>(values.size() / 3);
  IntersectionCurveRecovery result{uses[0]->use.edge, std::move(curve), {}};
  for (const auto* use : uses)
    result.uses.push_back({use->use.fin, use->start, use->end});
  return Return::Ok(std::move(result));
}
}  // namespace openswstep::internal
