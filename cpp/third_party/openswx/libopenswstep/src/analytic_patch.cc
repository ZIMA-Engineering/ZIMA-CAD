// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "analytic_patch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <utility>

#include "nurbs_wire.h"
#include "openparasolid/evaluate.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
using I = b::Interval;
using V = b::Vector;
using Polynomial = std::vector<I>;
constexpr long double kPi = std::numbers::pi_v<long double>;
ParseError Failure(const char* message) {
  return {ErrorCode::kUnsupportedFormat, 0, message};
}
ParseError Limit() {
  return {ErrorCode::kResourceLimit, 0,
          "Analytic trim certificate work budget exhausted"};
}
Vector3 Cross(Vector3 a, Vector3 c) {
  return {a.y * c.z - a.z * c.y, a.z * c.x - a.x * c.z, a.x * c.y - a.y * c.x};
}
double Dot(Vector3 a, Vector3 c) { return a.x * c.x + a.y * c.y + a.z * c.z; }
I Hull(I a, I c) { return {std::min(a.low, c.low), std::max(a.high, c.high)}; }
I Square(I a) {
  if (!b::Valid(a)) return b::Unbounded();
  if (a.low <= 0 && a.high >= 0)
    return b::Enclose(0, std::max(a.low * a.low, a.high * a.high));
  return b::Enclose(std::min(a.low * a.low, a.high * a.high),
                    std::max(a.low * a.low, a.high * a.high));
}
I Sqrt(I a) {
  return !b::Valid(a) || a.high < 0
             ? b::Unbounded()
             : b::Enclose(std::sqrt(std::max(0.L, a.low)), std::sqrt(a.high));
}
I Sin(I a) {
  if (!b::Valid(a)) return b::Unbounded();
  if (a.high - a.low >= 2 * kPi) return {-1, 1};
  I out = b::Enclose(std::min(std::sin(a.low), std::sin(a.high)),
                     std::max(std::sin(a.low), std::sin(a.high)));
  if (std::ceil((a.low - kPi / 2) / (2 * kPi)) <=
      std::floor((a.high - kPi / 2) / (2 * kPi)))
    out.high = 1;
  if (std::ceil((a.low + kPi / 2) / (2 * kPi)) <=
      std::floor((a.high + kPi / 2) / (2 * kPi)))
    out.low = -1;
  return out;
}
I Cos(I a) { return Sin(b::Add(a, b::Exact(kPi / 2))); }
long double Middle(I x) { return std::midpoint(x.low, x.high); }
I Angle(I y, I x, long double anchor) {
  if (!b::Valid(x) || !b::Valid(y) ||
      (x.low <= 0 && x.high >= 0 && y.low <= 0 && y.high >= 0))
    return b::Unbounded();
  I out{b::kInfinity, -b::kInfinity};
  for (auto a : {x.low, x.high})
    for (auto c : {y.low, y.high}) {
      const auto angle =
          anchor + std::remainder(std::atan2(c, a) - anchor, 2 * kPi);
      out = Hull(out, b::Enclose(angle, angle));
    }
  return out.high - out.low >= kPi ? b::Unbounded() : out;
}
unsigned Choose(unsigned n, unsigned k) {
  unsigned v = 1;
  for (unsigned i = 1; i <= k; ++i) v = v * (n + 1 - i) / i;
  return v;
}
Polynomial Product(const Polynomial& a, const Polynomial& c) {
  const auto p = static_cast<unsigned>(a.size() - 1),
             q = static_cast<unsigned>(c.size() - 1);
  Polynomial out(p + q + 1);
  for (unsigned i = 0; i <= p; ++i)
    for (unsigned j = 0; j <= q; ++j)
      out[i + j] = b::Add(out[i + j],
                          b::Mul(b::Div(b::Exact(Choose(p, i) * Choose(q, j)),
                                        b::Exact(Choose(p + q, i + j))),
                                 b::Mul(a[i], c[j])));
  return out;
}
Polynomial Add(Polynomial a, const Polynomial& c, long double factor = 1) {
  for (std::size_t i = 0; i < a.size(); ++i)
    a[i] = b::Add(a[i], b::Mul(b::Exact(factor), c[i]));
  return a;
}
Polynomial Scale(Polynomial a, I factor) {
  for (auto& v : a) v = b::Mul(v, factor);
  return a;
}
struct Piece {
  // Homogeneous source coordinates relative to the analytic surface origin.
  std::array<V, 4> h{};
  std::array<I, 4> w{};
  unsigned degree = 1, depth = 0;
  std::optional<I> fixed_v;
};
std::pair<Piece, Piece> Split(const Piece& p) {
  auto h = p.h;
  auto w = p.w;
  Piece left, right;
  left.fixed_v = right.fixed_v = p.fixed_v;
  left.degree = right.degree = p.degree;
  left.depth = right.depth = p.depth + 1;
  for (unsigned level = 0; level <= p.degree; ++level) {
    left.h[level] = h[0];
    left.w[level] = w[0];
    right.h[p.degree - level] = h[p.degree - level];
    right.w[p.degree - level] = w[p.degree - level];
    for (unsigned j = 0; j + level < p.degree; ++j) {
      w[j] = b::Mul(b::Add(w[j], w[j + 1]), b::Exact(.5));
      for (unsigned k = 0; k < 3; ++k)
        h[j][k] = b::Mul(b::Add(h[j][k], h[j + 1][k]), b::Exact(.5));
    }
  }
  return {left, right};
}
struct Sample {
  V p, d;
};
Sample Enclose(const Piece& p) {
  // Coordinates relative to the first point. With changing weights, the
  // quotient rule would otherwise multiply the distance to the origin with the
  // width of the bounds.
  V first{};
  std::array<V, 4> controls = p.h;
  for (unsigned k = 0; k < 3; ++k) {
    first[k] = b::Exact(Middle(b::Div(p.h[0][k], p.w[0])));
    for (unsigned i = 0; i <= p.degree; ++i)
      controls[i][k] = b::Sub(p.h[i][k], b::Mul(first[k], p.w[i]));
  }
  I w = p.w[0], dw{b::kInfinity, -b::kInfinity};
  V h = controls[0], dh{};
  for (auto& v : dh) v = {b::kInfinity, -b::kInfinity};
  for (unsigned i = 1; i <= p.degree; ++i) {
    w = Hull(w, p.w[i]);
    dw = Hull(dw, b::Mul(b::Sub(p.w[i], p.w[i - 1]), b::Exact(p.degree)));
    for (unsigned k = 0; k < 3; ++k) {
      h[k] = Hull(h[k], controls[i][k]);
      dh[k] = Hull(dh[k],
                   b::Mul(b::Sub(controls[i][k], controls[i - 1][k]),
                          b::Exact(p.degree)));
    }
  }
  Sample out;
  for (unsigned k = 0; k < 3; ++k) {
    out.p[k] = b::Add(first[k], b::Div(h[k], w));
    out.d[k] = b::Div(b::Sub(b::Mul(dh[k], w), b::Mul(h[k], dw)), Square(w));
  }
  return out;
}
struct Surface {
  enum class Kind { kCylinder, kCone, kTorus, kSphere };
  Kind kind;
  Vector3 origin, x, y, z;
  double radius = 0, major = 0, slope = 0;
  double u_scale = 1, v_scale = 1;
  // Elliptic rings (kTorus): the axial semi-axis of the generator is
  // radius / stretch, and offset is the distance of its plane from the axis.
  double stretch = 1, offset = 0;
  V displacement{};
  I Offset2() const { return b::Mul(b::Exact(offset), b::Exact(offset)); }
  // Distance from the axis within the generator's plane.
  I Inside(I rho2) const {
    return offset == 0 ? Sqrt(rho2) : Sqrt(b::Sub(rho2, Offset2()));
  }
  I AxialRadius() const { return b::Div(b::Exact(radius), b::Exact(stretch)); }
  V Local(Vector3 p) const {
    const auto delta = b::Diff(p, origin);
    return {b::Dot(delta, b::Vec(x)), b::Dot(delta, b::Vec(y)),
            stretch == 1 ? b::Dot(delta, b::Vec(z))
                         : b::Mul(b::Exact(stretch), b::Dot(delta, b::Vec(z)))};
  }
};
Result<Surface> ReadSurface(const GeometryPayload& payload, Vector3 origin,
                            double tolerance,
                            const EllipticRing* ring = nullptr) {
  Surface out;
  if (const auto* c = std::get_if<CylinderGeometry>(&payload)) {
    out.kind = Surface::Kind::kCylinder;
    out.origin = c->origin;
    out.x = c->x_axis;
    out.z = c->axis;
    out.radius = c->radius;
    out.u_scale = c->radius;
  } else if (const auto* cone = std::get_if<ConeGeometry>(&payload)) {
    out.kind = Surface::Kind::kCone;
    out.origin = cone->origin;
    out.x = cone->x_axis;
    out.z = cone->axis;
    out.radius = cone->radius;
    out.slope = cone->sin_half_angle / cone->cos_half_angle;
    out.u_scale = std::max(cone->radius, tolerance);
  } else if (const auto* sphere = std::get_if<SphereGeometry>(&payload)) {
    // Longitude and height; the poles lie outside this chart.
    out.kind = Surface::Kind::kSphere;
    out.origin = sphere->center;
    out.x = sphere->x_axis;
    out.z = sphere->axis;
    out.radius = sphere->radius;
    out.u_scale = sphere->radius;
  } else if (const auto* torus = std::get_if<TorusGeometry>(&payload)) {
    out.kind = Surface::Kind::kTorus;
    out.origin = torus->center;
    out.x = torus->x_axis;
    out.z = torus->axis;
    out.radius = torus->minor_radius;
    out.major = torus->major_radius;
    out.u_scale = torus->major_radius;
    out.v_scale = torus->minor_radius;
    if (ring) {
      out.stretch = torus->minor_radius / ring->axial_radius;
      out.offset = ring->plane_offset;
      out.v_scale = std::min(torus->minor_radius, ring->axial_radius);
      if (!std::isfinite(out.offset) || !std::isfinite(out.stretch) ||
          ring->axial_radius <= tolerance)
        return Result<Surface>::Err(
            Failure("General elliptic ring trims require finite radii"));
    }
    if (out.major <= out.radius + tolerance)
      return Result<Surface>::Err(
          Failure("General torus trims require a regular ring support"));
  } else
    return Result<Surface>::Err(
        Failure(
        "General analytic trims require cylinder/cone/sphere/torus supports"));
  if (!std::isfinite(out.slope) || !std::isfinite(out.radius) ||
      !std::isfinite(out.major) ||
      !std::isfinite(std::hypot(out.x.x, out.x.y, out.x.z)) ||
      !std::isfinite(std::hypot(out.z.x, out.z.y, out.z.z)) ||
      !std::isfinite(std::hypot(out.origin.x, out.origin.y, out.origin.z)) ||
      out.radius <= tolerance ||
      std::abs(std::hypot(out.x.x, out.x.y, out.x.z) - 1) > 1e-13 ||
      std::abs(std::hypot(out.z.x, out.z.y, out.z.z) - 1) > 1e-13 ||
      std::abs(Dot(out.x, out.z)) > 1e-13)
    return Result<Surface>::Err(
        Failure("Analytic trim support frame is unresolved"));
  out.y = Cross(out.z, out.x);
  const auto d = b::Diff(out.origin, origin);
  out.displacement = {b::Dot(d, b::Vec(out.x)), b::Dot(d, b::Vec(out.y)),
                      b::Dot(d, b::Vec(out.z))};
  return Result<Surface>::Ok(out);
}
struct UV {
  std::array<I, 2> box, derivative;
};
UV ParameterBounds(const Surface& s, const Sample& sample,
                   std::array<long double, 2> anchor) {
  UV out;
  const auto& p = sample.p;
  const auto& d = sample.d;
  const auto rho2 = b::Add(Square(p[0]), Square(p[1]));
  out.box[0] = Angle(p[1], p[0], anchor[0]);
  out.derivative[0] =
      b::Div(b::Sub(b::Mul(p[0], d[1]), b::Mul(p[1], d[0])), rho2);
  if (s.kind == Surface::Kind::kTorus) {
    const auto inside = s.Inside(rho2);
    const auto radial = b::Sub(inside, b::Exact(s.major));
    out.box[1] = Angle(p[2], radial, anchor[1]);
    const auto dr =
        b::Div(b::Add(b::Mul(p[0], d[0]), b::Mul(p[1], d[1])), inside);
    out.derivative[1] = b::Div(b::Sub(b::Mul(radial, d[2]), b::Mul(p[2], dr)),
                               b::Add(Square(radial), Square(p[2])));
  } else {
    out.box[1] = p[2];
    out.derivative[1] = d[2];
  }
  return out;
}
UV PieceBounds(const Surface& s, const Piece& p,
               std::array<long double, 2> anchor) {
  auto uv = ParameterBounds(s, Enclose(p), anchor);
  if (p.fixed_v) {
    auto v = *p.fixed_v;
    if (s.kind == Surface::Kind::kTorus) {
      const auto shift = anchor[1] +
                         std::remainder(Middle(v) - anchor[1], 2 * kPi) -
                         Middle(v);
      v = b::Add(v, b::Exact(shift));
    }
    uv.box[1] = v;
    const auto error = 8 * (v.high - v.low);
    uv.derivative[1] = b::Enclose(-error, error);
  }
  return uv;
}
std::array<long double, 2> EndUV(const Surface& s, const Piece& p, unsigned end,
                                 std::array<long double, 2> anchor) {
  Sample value{};
  for (unsigned k = 0; k < 3; ++k) value.p[k] = b::Div(p.h[end][k], p.w[end]);
  const auto uv = ParameterBounds(s, value, anchor);
  return {Middle(uv.box[0]), Middle(uv.box[1])};
}
Result<std::vector<Piece>> Pieces(std::span<const PlanarCurve> curves,
                                  const Surface& s, uint64_t& checks) {
  std::vector<Piece> out;
  const auto set = [&](Piece& p, unsigned i, Vector3 point, double weight) {
    p.w[i] = b::Exact(weight);
    const auto local = s.Local(point);
    for (unsigned k = 0; k < 3; ++k) p.h[i][k] = b::Mul(local[k], p.w[i]);
  };
  for (const auto& c : curves) {
    if (!c.geometry || !std::isfinite(c.start) || !std::isfinite(c.end) ||
        c.start == c.end)
      return Result<std::vector<Piece>>::Err(
          Failure("Analytic trim interval is invalid"));
    if (const auto* n = std::get_if<NurbsCurveGeometry>(c.geometry)) {
      if (n->axis.degree > 3 || n->axis.degree < 1)
        return Result<std::vector<Piece>>::Err(
            Failure("Analytic trim spline degree exceeds three"));
      const auto restricted = RestrictNurbsWire(*n, c.start, c.end, checks);
      if (!restricted.ok())
        return Result<std::vector<Piece>>::Err(restricted.error());
      const auto& r = restricted.value();
      for (std::size_t j = 0; j + 1 < r.axis.knots.size(); ++j) {
        const auto index = c.end > c.start ? j : r.axis.knots.size() - 2 - j;
        const auto span = RestrictNurbsWire(r, r.axis.knots[index],
                                            r.axis.knots[index + 1], checks);
        if (!span.ok()) return Result<std::vector<Piece>>::Err(span.error());
        const auto& net = span.value().controls;
        Piece p;
        p.degree = n->axis.degree;
        for (unsigned k = 0; k <= p.degree; ++k) {
          const auto at = net.dimension * (c.end > c.start ? k : p.degree - k);
          const double w = net.rational ? net.values[at + 3] : 1;
          if (w <= 0)
            return Result<std::vector<Piece>>::Err(
                Failure("Analytic trim spline weights must be positive"));
          set(p, k,
              {net.values[at] / w, net.values[at + 1] / w,
               net.values[at + 2] / w},
              w);
        }
        out.push_back(p);
      }
      continue;
    }
    const auto* circle = std::get_if<CircleGeometry>(c.geometry);
    const auto* ellipse = std::get_if<EllipseGeometry>(c.geometry);
    if (!circle && !ellipse &&
        !std::holds_alternative<LineGeometry>(*c.geometry))
      return Result<std::vector<Piece>>::Err(
          Failure("Analytic trim curve basis is unsupported"));
    const double span = c.end - c.start;
    if (!b::Spend(checks, 16)) return Result<std::vector<Piece>>::Err(Limit());
    unsigned count = 1;
    if (circle || ellipse) {
      if (std::abs(span) > 2 * std::numbers::pi + 1e-12)
        return Result<std::vector<Piece>>::Err(
            Failure("Analytic trim conic exceeds one turn"));
      count = static_cast<unsigned>(
          std::max(1., std::ceil(std::abs(span) / (std::numbers::pi / 4))));
    }
    for (unsigned j = 0; j < count; ++j) {
      const double a = std::lerp(c.start, c.end,
                                 static_cast<double>(j) / count),
                   d = std::lerp(c.start, c.end,
                                 static_cast<double>(j + 1) / count);
      Piece p;
      p.degree = circle || ellipse ? 2u : 1u;
      for (unsigned k = 0; k <= p.degree; ++k) {
        const double t = k == 0 ? a : k == p.degree ? d : std::midpoint(a, d);
        const auto evaluated = EvaluateCurve(*c.geometry, t);
        if (!evaluated.ok())
          return Result<std::vector<Piece>>::Err(evaluated.error());
        auto point = evaluated.value().position;
        const double w = k == 1 && p.degree == 2 ? std::cos((d - a) / 2) : 1;
        if (w != 1) {
          const auto center = circle ? circle->center : ellipse->center;
          point = {center.x + (point.x - center.x) / w,
                   center.y + (point.y - center.y) / w,
                   center.z + (point.z - center.z) / w};
        }
        set(p, k, point, w);
      }
      if (circle) {
        const auto center = s.Local(circle->center);
        const auto alignment = Cross(circle->normal, s.z);
        const auto error =
            64 * std::numeric_limits<double>::epsilon() *
            std::max({std::abs(circle->center.x), std::abs(circle->center.y),
                      std::abs(circle->center.z), circle->radius});
        if (std::abs(std::hypot(circle->normal.x, circle->normal.y,
                                circle->normal.z) -
                     1) < 1e-14 &&
            std::abs(std::hypot(circle->x_axis.x, circle->x_axis.y,
                                circle->x_axis.z) -
                     1) < 1e-14 &&
            std::abs(Dot(circle->x_axis, s.z)) * circle->radius < error &&
            std::hypot(alignment.x, alignment.y, alignment.z) * circle->radius <
                error &&
            std::hypot(Middle(center[0]), Middle(center[1])) < error) {
          const auto axial = error * std::max(1., s.stretch);
          const auto z =
              b::Enclose(Middle(center[2]) - axial, Middle(center[2]) + axial);
          const auto radial = b::Sub(
              s.Inside(Square(b::Enclose(circle->radius - error,
                                         circle->radius + error))),
              b::Exact(s.major));
          p.fixed_v = s.kind == Surface::Kind::kTorus
                          ? Angle(z, radial,
                                  std::atan2(Middle(z), Middle(radial)))
                          : z;
        }
      }
      out.push_back(p);
    }
  }
  return Result<std::vector<Piece>>::Ok(std::move(out));
}
bool Membership(const Surface& s, const Piece& p, double tolerance) {
  Polynomial x, y, z, w;
  long double minw = b::kInfinity;
  for (unsigned i = 0; i <= p.degree; ++i) {
    x.push_back(p.h[i][0]);
    y.push_back(p.h[i][1]);
    z.push_back(p.h[i][2]);
    w.push_back(p.w[i]);
    minw = std::min(minw, p.w[i].low);
  }
  auto radial = Add(Product(x, x), Product(y, y));
  const auto ww = Product(w, w);
  if (s.offset != 0)
    radial = Add(radial, Scale(ww, b::Mul(b::Exact(-1), s.Offset2())));
  Polynomial residual;
  long double denominator = 0;
  unsigned degree = 2;
  if (s.kind == Surface::Kind::kTorus) {
    const auto a =
        Add(Add(radial, Product(z, z)),
            Scale(ww, b::Sub(b::Mul(b::Exact(s.major), b::Exact(s.major)),
                             b::Mul(b::Exact(s.radius), b::Exact(s.radius)))));
    residual = Add(Product(a, a),
                   Scale(Product(radial, ww),
                         b::Mul(b::Exact(-4),
                                b::Mul(b::Exact(s.major), b::Exact(s.major)))));
    // At the distance d from the tube the residual is at least
    // d (2r - d) (2(R - r) - d) (2R - d), which increases up to the tolerance
    // and well beyond it. ReadSurface keeps all factors positive.
    denominator = (2.L * s.radius - tolerance) *
                  (2.L * (static_cast<long double>(s.major) - s.radius) -
                   tolerance) *
                  (2.L * s.major - tolerance) * std::min(1., s.stretch);
    degree = 4;
  } else if (s.kind == Surface::Kind::kCone) {
    const auto radius =
        Add(Scale(w, b::Exact(s.radius)), Scale(z, b::Exact(s.slope)));
    residual = Add(radial, Product(radius, radius), -1);
    I range{b::kInfinity, -b::kInfinity};
    for (unsigned i = 0; i <= p.degree; ++i)
      range = Hull(range, b::Div(radius[i], w[i]));
    denominator =
        range.low * std::hypot(1.L, static_cast<long double>(s.slope));
  } else {
    residual = Add(
        s.kind == Surface::Kind::kSphere ? Add(radial, Product(z, z)) : radial,
        Scale(ww, b::Mul(b::Exact(-s.radius), b::Exact(s.radius))));
    // At the distance d the residual is at least d (2r - d).
    denominator = 2.L * s.radius - tolerance;
  }
  if (denominator <= 0 || minw <= 0) return false;
  long double maximum = 0;
  for (auto coefficient : residual) {
    if (!b::Valid(coefficient)) return false;
    maximum = std::max(maximum, std::max(std::abs(coefficient.low),
                                         std::abs(coefficient.high)));
  }
  return maximum / (std::pow(minw, degree) * denominator) <= tolerance;
}
struct Segment {
  Piece p;
  UV uv;
  std::array<long double, 2> a, c;
};
std::array<long double, 2> Scaled(const Surface& s,
                                  std::array<long double, 2> p) {
  return {p[0] * s.u_scale, p[1] * s.v_scale};
}
std::array<I, 2> Scaled(const Surface& s, std::array<I, 2> p) {
  return {b::Mul(p[0], b::Exact(s.u_scale)), b::Mul(p[1], b::Exact(s.v_scale))};
}
I Projection(const std::array<I, 2>& d, std::array<long double, 2> axis) {
  return b::Add(b::Mul(d[0], b::Exact(axis[0])),
                b::Mul(d[1], b::Exact(axis[1])));
}
bool Regular(const Surface& s, const Segment& p) {
  for (unsigned k = 0; k < 2; ++k)
    if (!b::Valid(p.uv.box[k]) || !b::Valid(p.uv.derivative[k])) return false;
  const auto a = Scaled(s, p.a), c = Scaled(s, p.c);
  const auto d = Scaled(s, p.uv.derivative);
  return Projection(d, {c[0] - a[0], c[1] - a[1]}).low > 0;
}
bool Join(const Surface& s, const Segment& a, const Segment& c,
          double tolerance) {
  const auto a0 = Scaled(s, a.a), a1 = Scaled(s, a.c), c0 = Scaled(s, c.a),
             c1 = Scaled(s, c.c);
  const auto la = std::hypot(a1[0] - a0[0], a1[1] - a0[1]),
             lc = std::hypot(c1[0] - c0[0], c1[1] - c0[1]);
  if (la == 0 || lc == 0 ||
      std::hypot(a1[0] - c0[0], a1[1] - c0[1]) > tolerance)
    return false;
  std::array<long double, 2> axis{(a1[0] - a0[0]) / la + (c1[0] - c0[0]) / lc,
                                  (a1[1] - a0[1]) / la + (c1[1] - c0[1]) / lc};
  const auto norm = std::hypot(axis[0], axis[1]);
  if (norm == 0) return false;
  for (auto& x : axis) x /= norm;
  const auto da = Scaled(s, a.uv.derivative), dc = Scaled(s, c.uv.derivative);
  const auto pa = Projection(da, axis), pc = Projection(dc, axis);
  if (pa.low <= 0 || pc.low <= 0) return false;
  const auto overlap =
      std::max(0.L, -((c0[0] - a1[0]) * axis[0] + (c0[1] - a1[1]) * axis[1]));
  const auto speed = [](std::array<I, 2> d) {
    return std::hypot(std::max(std::abs(d[0].low), std::abs(d[0].high)),
                      std::max(std::abs(d[1].low), std::abs(d[1].high)));
  };
  return overlap * speed(da) / pa.low <= tolerance &&
         overlap * speed(dc) / pc.low <= tolerance;
}
bool Separate(const Surface& s, const Segment& a, const Segment& c,
              double tolerance) {
  const auto x = Scaled(s, a.uv.box), y = Scaled(s, c.uv.box);
  return x[0].low - y[0].high > tolerance || y[0].low - x[0].high > tolerance ||
         x[1].low - y[1].high > tolerance || y[1].low - x[1].high > tolerance;
}
std::pair<Segment, Segment> SplitSegment(const Surface& s, const Segment& old) {
  const auto [left, right] = Split(old.p);
  const auto mid = EndUV(s, left, left.degree, old.a);
  return {{left, PieceBounds(s, left, old.a), old.a, mid},
          {right, PieceBounds(s, right, mid), mid, old.c}};
}
bool CertifySeparate(
    const Surface& s, const Segment& a, const Segment& c, double tolerance,
    uint64_t& checks,
    std::optional<std::array<long double, 2>> joint = std::nullopt) {
  std::vector<std::pair<Segment, Segment>> pending{{a, c}};
  while (!pending.empty()) {
    if (!b::Spend(checks, 1)) return false;
    auto [x, y] = pending.back();
    pending.pop_back();
    if (Separate(s, x, y, joint ? 0 : tolerance)) continue;
    if (joint) {
      const auto within = [&](const Segment& z) {
        const auto box = Scaled(s, z.uv.box);
        const auto dx = std::max(std::abs(box[0].low - (*joint)[0]),
                                 std::abs(box[0].high - (*joint)[0])),
                   dy = std::max(std::abs(box[1].low - (*joint)[1]),
                                 std::abs(box[1].high - (*joint)[1]));
        return std::hypot(dx, dy) <= tolerance;
      };
      if (within(x) || within(y)) continue;
    }
    const auto width = [&](const Segment& v) {
      const auto box = Scaled(s, v.uv.box);
      return std::hypot(box[0].high - box[0].low, box[1].high - box[1].low);
    };
    if (width(x) > width(y)) {
      if (x.p.depth >= 20) return false;
      const auto [left, right] = SplitSegment(s, x);
      pending.push_back({left, y});
      pending.push_back({right, y});
    } else {
      if (y.p.depth >= 20) return false;
      const auto [left, right] = SplitSegment(s, y);
      pending.push_back({x, left});
      pending.push_back({x, right});
    }
  }
  return true;
}
// The segment in another copy of the periodic parameter chart.
Segment Shifted(Segment p, int turns_u, int turns_v) {
  const auto du = turns_u * 2 * kPi, dv = turns_v * 2 * kPi;
  if (turns_u) p.uv.box[0] = b::Add(p.uv.box[0], b::Exact(du));
  if (turns_v) p.uv.box[1] = b::Add(p.uv.box[1], b::Exact(dv));
  p.a[0] += du;
  p.c[0] += du;
  p.a[1] += dv;
  p.c[1] += dv;
  return p;
}
// V-antiderivative of (S - volume_origin) dot (S_u cross S_v).
// Stokes gives the oriented flux as -integral(Potential du) around the loop.
I Potential(const Surface& s, const UV& uv) {
  const auto u = uv.box[0], v = uv.box[1];
  const auto radial = b::Add(b::Mul(s.displacement[0], Cos(u)),
                             b::Mul(s.displacement[1], Sin(u)));
  if (s.kind == Surface::Kind::kCylinder)
    return b::Mul(v, b::Add(b::Mul(b::Exact(s.radius), b::Exact(s.radius)),
                            b::Mul(b::Exact(s.radius), radial)));
  if (s.kind == Surface::Kind::kSphere) {
    // Height chart: S_u cross S_v is the radius vector itself.
    const auto r2 = b::Mul(b::Exact(s.radius), b::Exact(s.radius));
    const auto rho = Sqrt(b::Sub(r2, Square(v)));
    const auto ratio = b::Div(v, b::Exact(s.radius));
    if (!b::Valid(ratio) || ratio.low <= -1 || ratio.high >= 1)
      return b::Unbounded();
    const auto angle = b::Enclose(std::asin(ratio.low), std::asin(ratio.high));
    const auto area =
        b::Mul(b::Exact(.5), b::Add(b::Mul(v, rho), b::Mul(r2, angle)));
    return b::Add(b::Add(b::Mul(r2, v), b::Mul(radial, area)),
                  b::Mul(s.displacement[2],
                         b::Mul(b::Exact(.5), Square(v))));
  }
  if (s.kind == Surface::Kind::kCone) {
    const auto first = b::Add(b::Mul(b::Exact(s.radius), v),
                              b::Mul(b::Exact(s.slope / 2), Square(v)));
    return b::Mul(first,
                  b::Add(b::Sub(b::Exact(s.radius),
                                b::Mul(b::Exact(s.slope), s.displacement[2])),
                         radial));
  }
  const auto r = b::Exact(s.radius), R = b::Exact(s.major), sinv = Sin(v),
             cosv = Cos(v);
  const auto cos2integral =
      b::Add(b::Mul(v, b::Exact(.5)),
             b::Mul(Sin(b::Mul(v, b::Exact(2))), b::Exact(.25)));
  // Elliptic rings: the transverse part uses the distance within the
  // generator's plane; the caller adds the bound of that replacement.
  auto result = b::Add(b::Mul(b::Add(b::Mul(R, R), s.Offset2()), sinv),
                       b::Mul(b::Mul(R, r), cos2integral));
  result = b::Add(result,
                  b::Add(b::Mul(b::Mul(r, R), v), b::Mul(b::Mul(r, r), sinv)));
  result = b::Add(
      result, b::Mul(radial, b::Add(b::Mul(R, sinv), b::Mul(r, cos2integral))));
  return b::Add(
      b::Mul(s.AxialRadius(), result),
      b::Mul(b::Mul(r, s.displacement[2]),
             b::Add(b::Mul(b::Mul(R, cosv), b::Exact(-1)),
                    b::Mul(b::Mul(r, Square(sinv)), b::Exact(.5)))));
}
// Derivative of the potential along U. Only the transverse displacement of the
// volume origin depends on the angle.
I PotentialAlongU(const Surface& s, const UV& uv) {
  const auto u = uv.box[0], v = uv.box[1];
  const auto turn = b::Sub(b::Mul(s.displacement[1], Cos(u)),
                           b::Mul(s.displacement[0], Sin(u)));
  if (s.kind == Surface::Kind::kCylinder)
    return b::Mul(turn, b::Mul(b::Exact(s.radius), v));
  if (s.kind == Surface::Kind::kCone)
    return b::Mul(turn, b::Add(b::Mul(b::Exact(s.radius), v),
                               b::Mul(b::Exact(s.slope / 2), Square(v))));
  if (s.kind == Surface::Kind::kSphere) {
    const auto r2 = b::Mul(b::Exact(s.radius), b::Exact(s.radius));
    const auto ratio = b::Div(v, b::Exact(s.radius));
    if (!b::Valid(ratio) || ratio.low <= -1 || ratio.high >= 1)
      return b::Unbounded();
    return b::Mul(
        turn,
        b::Mul(b::Exact(.5),
               b::Add(b::Mul(v, Sqrt(b::Sub(r2, Square(v)))),
                      b::Mul(r2, b::Enclose(std::asin(ratio.low),
                                            std::asin(ratio.high))))));
  }
  const auto cos2integral =
      b::Add(b::Mul(v, b::Exact(.5)),
             b::Mul(Sin(b::Mul(v, b::Exact(2))), b::Exact(.25)));
  return b::Mul(b::Mul(turn, s.AxialRadius()),
                b::Add(b::Mul(b::Exact(s.major), Sin(v)),
                       b::Mul(b::Exact(s.radius), cos2integral)));
}
I Density(const Surface& s, const UV& uv) {
  const auto u = uv.box[0], v = uv.box[1];
  const auto radial = b::Add(b::Mul(s.displacement[0], Cos(u)),
                             b::Mul(s.displacement[1], Sin(u)));
  if (s.kind == Surface::Kind::kCylinder)
    return b::Add(b::Mul(b::Exact(s.radius), b::Exact(s.radius)),
                  b::Mul(b::Exact(s.radius), radial));
  if (s.kind == Surface::Kind::kSphere) {
    const auto r2 = b::Mul(b::Exact(s.radius), b::Exact(s.radius));
    return b::Add(b::Add(r2, b::Mul(radial, Sqrt(b::Sub(r2, Square(v))))),
                  b::Mul(s.displacement[2], v));
  }
  if (s.kind == Surface::Kind::kCone)
    return b::Mul(
        b::Add(b::Exact(s.radius), b::Mul(b::Exact(s.slope), v)),
        b::Add(radial, b::Sub(b::Exact(s.radius),
                              b::Mul(b::Exact(s.slope), s.displacement[2]))));
  const auto inside =
      b::Add(b::Exact(s.major), b::Mul(b::Exact(s.radius), Cos(v)));
  const auto outward = b::Add(
      b::Mul(s.AxialRadius(),
             b::Add(b::Add(b::Mul(b::Exact(s.major), Cos(v)),
                           b::Exact(s.radius)),
                    b::Mul(radial, Cos(v)))),
      b::Mul(b::Exact(s.radius), b::Mul(s.displacement[2], Sin(v))));
  return b::Add(b::Mul(inside, outward),
                b::Mul(b::Mul(s.Offset2(), s.AxialRadius()), Cos(v)));
}
Result<I> Integrate(const Surface& s, const std::vector<Segment>& segments,
                    long double goal, uint64_t& checks) {
  I sum{};
  struct Task {
    Piece p;
    std::array<long double, 2> a, c;
    long double goal;
  };
  for (const auto& segment : segments) {
    if (segment.p.fixed_v) {
      const auto v = *segment.p.fixed_v;
      UV uv = segment.uv;
      uv.box[1] = b::Exact(Middle(v));
      uv.box[0] = b::Exact(0);
      const auto g0 = Potential(s, uv);
      uv.box[0] = b::Exact(kPi);
      const auto gp = Potential(s, uv);
      uv.box[0] = b::Exact(kPi / 2);
      const auto g1 = Potential(s, uv);
      uv.box[0] = b::Exact(-kPi / 2);
      const auto gm = Potential(s, uv);
      const auto base = b::Mul(b::Add(g0, gp), b::Exact(.5)),
                 cosine = b::Mul(b::Sub(g0, gp), b::Exact(.5)),
                 sine = b::Mul(b::Sub(g1, gm), b::Exact(.5));
      const auto a = b::Exact(segment.a[0]), c = b::Exact(segment.c[0]);
      auto integral = b::Add(b::Mul(base, b::Sub(c, a)),
                             b::Sub(b::Mul(cosine, b::Sub(Sin(c), Sin(a))),
                                    b::Mul(sine, b::Sub(Cos(c), Cos(a)))));
      uv = segment.uv;
      uv.box[1] = v;
      const auto density = Density(s, uv);
      const auto error =
          std::max(std::abs(density.low), std::abs(density.high)) *
          (v.high - v.low) / 2 * std::abs(segment.c[0] - segment.a[0]);
      integral = b::Add(integral, b::Enclose(-error, error));
      if (!b::Valid(integral))
        return Result<I>::Err(
            Failure("Analytic circular trim integral is unrepresentable"));
      sum = b::Add(sum, integral);
      continue;
    }
    std::vector<Task> pending{
        {segment.p, segment.a, segment.c, goal / segments.size()}};
    while (!pending.empty()) {
      if (!b::Spend(checks, 64))
        return Result<I>::Err(
            {ErrorCode::kResourceLimit, 0,
             "Analytic trim volume integration budget exhausted"});
      auto task = pending.back();
      pending.pop_back();
      const auto uv = ParameterBounds(s, Enclose(task.p), task.a);
      // Expand the potential about the center of the chord. The constant term
      // integrates exactly, and the linear terms vanish along the chord. What
      // remains is bounded by the variation of the gradient over the piece and
      // by the distance between the curve and its chord.
      UV center = uv;
      for (unsigned k = 0; k < 2; ++k)
        center.box[k] = b::Exact(std::midpoint(task.a[k], task.c[k]));
      const auto rounding = 64 * std::numeric_limits<double>::epsilon() *
                            (std::abs(task.a[0]) + std::abs(task.c[0]) + 1);
      const auto turn = b::Enclose(task.c[0] - task.a[0] - rounding,
                                   task.c[0] - task.a[0] + rounding);
      const auto magnitude = [](I x) {
        return b::Valid(x) ? std::max(std::abs(x.low), std::abs(x.high))
                           : b::kInfinity;
      };
      const std::array<I, 2> gradient{PotentialAlongU(s, uv), Density(s, uv)},
          middle{PotentialAlongU(s, center), Density(s, center)};
      const auto speed = magnitude(uv.derivative[0]);
      const auto bend_u = uv.derivative[0].high - uv.derivative[0].low,
                 bend_v = uv.derivative[1].high - uv.derivative[1].low;
      auto limit = 0.L;
      for (unsigned k = 0; k < 2; ++k)
        limit += magnitude(b::Sub(gradient[k], middle[k])) *
                 magnitude(b::Sub(uv.box[k], center.box[k])) * speed;
      // Integral of (V - V_center) dU; each coordinate differs from its chord
      // by at most a quarter of the range of its derivative.
      limit += magnitude(middle[1]) *
               (std::abs(task.c[1] - task.a[1]) * bend_u / 4 +
                bend_v / 4 * speed);
      limit += magnitude(middle[0]) * std::abs(task.c[0] - task.a[0]) *
               rounding;
      const auto integral =
          std::isfinite(limit)
              ? b::Add(b::Mul(Potential(s, center), turn),
                       b::Enclose(-limit * (1 + 1e-12L),
                                  limit * (1 + 1e-12L)))
              : b::Unbounded();
      if (b::Valid(integral) && integral.high - integral.low <= task.goal) {
        sum = b::Add(sum, integral);
        continue;
      }
      if (task.p.depth >= 24)
        return Result<I>::Err(
            Failure("Analytic trim volume integral is unresolved"));
      const auto [left, right] = Split(task.p);
      const auto mid = EndUV(s, left, left.degree, task.a);
      pending.push_back({right, mid, task.c, task.goal / 2});
      pending.push_back({left, task.a, mid, task.goal / 2});
    }
  }
  return Result<I>::Ok(sum);
}
// Boxes of the segments of a loop as an implicit binary tree. Node 1 is the
// root; segment i is the leaf count + i.
struct BoxTree {
  std::vector<std::array<I, 2>> nodes;
  std::size_t leaves = 1, count = 0;
  explicit BoxTree(const std::vector<Segment>& segments)
      : count(segments.size()) {
    while (leaves < count) leaves *= 2;
    nodes.resize(2 * leaves);
    for (std::size_t i = 0; i < count; ++i)
      nodes[leaves + i] = segments[i].uv.box;
    for (std::size_t i = leaves; i-- > 1;) {
      nodes[i] = nodes[2 * i];
      if (!Exists(2 * i + 1)) continue;
      for (unsigned k = 0; k < 2; ++k)
        nodes[i][k] = Hull(nodes[i][k], nodes[2 * i + 1][k]);
    }
  }
  bool Exists(std::size_t node) const {
    while (node < leaves) node *= 2;
    return node - leaves < count;
  }
};
// Calls `pair` for all segments of both loops whose boxes, with the second loop
// moved by whole turns, are not separated by the tolerance.
template <typename Pair>
Result<bool> VisitClosePairs(const Surface& s, const BoxTree& x,
                             const BoxTree& y, int turns_u, int turns_v,
                             double tolerance, uint64_t& checks,
                             const Pair& pair) {
  std::vector<std::pair<std::size_t, std::size_t>> pending{{1, 1}};
  const auto du = b::Exact(turns_u * 2 * kPi), dv = b::Exact(turns_v * 2 * kPi);
  while (!pending.empty()) {
    if (!b::Spend(checks, 1)) return Result<bool>::Err(Limit());
    const auto [i, j] = pending.back();
    pending.pop_back();
    const auto p = Scaled(s, x.nodes[i]);
    auto moved = y.nodes[j];
    if (turns_u) moved[0] = b::Add(moved[0], du);
    if (turns_v) moved[1] = b::Add(moved[1], dv);
    const auto q = Scaled(s, moved);
    if (p[0].low - q[0].high > tolerance || q[0].low - p[0].high > tolerance ||
        p[1].low - q[1].high > tolerance || q[1].low - p[1].high > tolerance)
      continue;
    const bool leaf_x = i >= x.leaves, leaf_y = j >= y.leaves;
    if (leaf_x && leaf_y) {
      const auto result = pair(i - x.leaves, j - y.leaves);
      if (!result.ok()) return result;
    } else if (!leaf_x && (leaf_y || i <= j)) {
      pending.push_back({2 * i, j});
      if (x.Exists(2 * i + 1)) pending.push_back({2 * i + 1, j});
    } else {
      pending.push_back({i, 2 * j});
      if (y.Exists(2 * j + 1)) pending.push_back({i, 2 * j + 1});
    }
  }
  return Result<bool>::Ok(true);
}
// A simple contractible chart boundary must also be disjoint from its
// periodic translates. Nested translated interiors are impossible because
// translation preserves area; disjoint boundaries therefore exclude overlap.
Result<bool> ValidateLoop(const Surface& s,
                          const std::vector<Segment>& segments,
                          double uv_tolerance, uint64_t& checks,
                          int winding = 0, int winding_v = 0) {
  const bool winds = winding != 0 || winding_v != 0;
  using Return = Result<bool>;
  const BoxTree tree(segments);
  for (std::size_t i = 0; i < segments.size(); ++i) {
    if (!b::Spend(checks, 1)) return Return::Err(Limit());
    const auto next = (i + 1) % segments.size();
    const auto following =
        next == 0 ? Shifted(segments[0], winding, winding_v) : segments[next];
    if (!Join(s, segments[i], following, uv_tolerance)) {
      const auto a = Scaled(s, segments[i].c), c = Scaled(s, following.a);
      if (std::hypot(a[0] - c[0], a[1] - c[1]) > uv_tolerance ||
          !CertifySeparate(
              s, segments[i], following, uv_tolerance, checks,
              std::array<long double, 2>{std::midpoint(a[0], c[0]),
                                         std::midpoint(a[1], c[1])}))
        return Return::Err(
            checks < 8 ? Limit()
                       : Failure("Analytic trim endpoint join is unresolved"));
    }
  }
  // Whether the loop between two segments stays within a few tolerances. They
  // are then close to each other, however long they are.
  const auto near_corner = [&](std::size_t from, std::size_t to) {
    constexpr double kExtent = 4;
    constexpr std::size_t kMaxSegments = 64;
    if (to - from > kMaxSegments) return false;
    auto box = Scaled(s, segments[(from + 1) % segments.size()].uv.box);
    for (std::size_t i = from + 2; i < to; ++i) {
      const auto next = Scaled(s, segments[i % segments.size()].uv.box);
      for (unsigned k = 0; k < 2; ++k) box[k] = Hull(box[k], next[k]);
    }
    return std::hypot(box[0].high - box[0].low, box[1].high - box[1].low) <=
           kExtent * uv_tolerance;
  };
  {
    const auto separate = VisitClosePairs(
        s, tree, tree, 0, 0, uv_tolerance, checks,
        [&](std::size_t i, std::size_t j) -> Result<bool> {
          if (j < i + 2 || (!winds && i == 0 && j + 1 == segments.size()))
            return Return::Ok(true);
          // Next to a sharp corner, the second neighbor is always closer than
          // the tolerance, and so are others if the segments are short. They
          // must not intersect.
          const bool corner = j == i + 2 ||
                              (!winds && i + segments.size() == j + 2) ||
                              near_corner(i, j) ||
                              (!winds && near_corner(j, i + segments.size()));
          if (CertifySeparate(s, segments[i], segments[j],
                              corner ? 0 : uv_tolerance, checks))
            return Return::Ok(true);
          return Return::Err(
              checks < 8
                  ? Limit()
                  : Failure(
                        "Analytic trim bounds intersect in parameter space"));
        });
    if (!separate.ok()) return separate;
    for (int shift_u = -1; shift_u <= 1; ++shift_u)
      for (int shift_v = (s.kind == Surface::Kind::kTorus ? -1 : 0);
           shift_v <= (s.kind == Surface::Kind::kTorus ? 1 : 0); ++shift_v) {
        if (shift_u == 0 && shift_v == 0) continue;
        I global_u = segments.front().uv.box[0],
          global_v = segments.front().uv.box[1];
        for (const auto& p : segments) {
          global_u = Hull(global_u, p.uv.box[0]);
          global_v = Hull(global_v, p.uv.box[1]);
        }
        if ((shift_u &&
             global_u.high - global_u.low + uv_tolerance / s.u_scale <
                 2 * kPi) ||
            (shift_v &&
             global_v.high - global_v.low + uv_tolerance / s.v_scale < 2 * kPi))
          continue;
        const auto copies = VisitClosePairs(
            s, tree, tree, shift_u, shift_v, uv_tolerance, checks,
            [&](std::size_t i, std::size_t j) -> Result<bool> {
              // Consecutive segments of a winding loop meet across the seam.
              if (winds &&
                  ((i + 1 == segments.size() && j == 0 && shift_u == winding &&
                    shift_v == winding_v) ||
                   (j + 1 == segments.size() && i == 0 && shift_u == -winding &&
                    shift_v == -winding_v)))
                return Return::Ok(true);
              if (CertifySeparate(s, segments[i],
                                  Shifted(segments[j], shift_u, shift_v),
                                  uv_tolerance, checks))
                return Return::Ok(true);
              return Return::Err(
                  checks < 8
                      ? Limit()
                      : Failure("Analytic trim intersects a periodic copy"));
            });
        if (!copies.ok()) return copies;
      }
  }
  return Return::Ok(true);
}
// Splits the curves of a loop into regular segments inside their parameter
// boxes. The angles continue along the loop.
Result<std::vector<Segment>> Segments(std::span<const PlanarCurve> curves,
                                      const Surface& s, double tolerance,
                                      uint64_t& checks) {
  using Return = Result<std::vector<Segment>>;
  const auto source = Pieces(curves, s, checks);
  if (!source.ok()) return Return::Err(source.error());
  std::vector<Segment> segments;
  // Start the angles at the first point: a loop at the angle opposite to an
  // arbitrary anchor could not be enclosed at any depth.
  std::array<long double, 2> anchor{};
  if (!source.value().empty()) {
    const auto& piece = source.value().front();
    std::array<long double, 3> p{};
    for (unsigned k = 0; k < 3; ++k)
      p[k] = Middle(b::Div(piece.h[0][k], piece.w[0]));
    anchor[0] = std::atan2(p[1], p[0]);
    if (s.kind == Surface::Kind::kTorus)
      anchor[1] = std::atan2(
          p[2], std::sqrt(std::max(0.L, p[0] * p[0] + p[1] * p[1] -
                                            Middle(s.Offset2()))) -
                    s.major);
  }
  for (const auto& initial : source.value()) {
    std::vector<Piece> pending{initial};
    while (!pending.empty()) {
      if (!b::Spend(checks, 32)) return Return::Err(Limit());
      const auto p = pending.back();
      pending.pop_back();
      const auto a = EndUV(s, p, 0, anchor), c = EndUV(s, p, p.degree, a);
      Segment segment{p, PieceBounds(s, p, a), a, c};
      const bool small =
          b::Valid(segment.uv.box[0]) &&
          segment.uv.box[0].high - segment.uv.box[0].low < .15L &&
          (s.kind != Surface::Kind::kTorus ||
           (b::Valid(segment.uv.box[1]) &&
            segment.uv.box[1].high - segment.uv.box[1].low < .15L));
      if (small && Regular(s, segment) && Membership(s, p, tolerance)) {
        if (segments.size() >= 100000) return Return::Err(Limit());
        segments.push_back(segment);
        anchor = c;
        continue;
      }
      if (p.depth >= 20)
        return Return::Err(Failure(
            "Analytic trim has no regular surface parameter enclosure"));
      const auto [left, right] = Split(p);
      pending.push_back(right);
      pending.push_back(left);
    }
  }
  if (segments.size() < 3)
    return Return::Err(Failure("Analytic trim needs a closed regular loop"));
  return Return::Ok(std::move(segments));
}
struct RegionLoop {
  std::vector<Segment> segments;
  int winding = 0;
  // Turns around the tube of a ring.
  int winding_v = 0;
  long double area2 = 0, area_error = 0;
  std::array<I, 2> box;
};
// Parity of the crossings of the loop, with all its copies around the axis,
// and the ray from the point towards increasing V. Empty if the loop cannot be
// resolved near the point, or if the ray meets its seam: copies of the seam
// differ by rounding.
std::optional<bool> CrossesAbove(const Surface& s, const RegionLoop& loop,
                                 std::array<long double, 2> p,
                                 uint64_t& checks) {
  const auto from_seam =
      std::remainder(p[0] - loop.segments.front().a[0], 2 * kPi);
  if (std::abs(from_seam) < 1e-12L) return std::nullopt;
  bool odd = false;
  for (std::size_t i = 0; i < loop.segments.size(); ++i) {
    auto segment = loop.segments[i];
    // Use common joints, so that the crossed chain has no gaps.
    segment.c = i + 1 < loop.segments.size()
                    ? loop.segments[i + 1].a
                    : std::array<long double, 2>{
                          loop.segments[0].a[0] + loop.winding * 2 * kPi,
                          loop.segments[0].a[1]};
    const auto first = static_cast<int>(
                   std::floor((p[0] - segment.uv.box[0].high) / (2 * kPi))),
               last = static_cast<int>(
                   std::ceil((p[0] - segment.uv.box[0].low) / (2 * kPi)));
    for (int turn = first; turn <= last; ++turn) {
      std::vector<Segment> pending{Shifted(segment, turn, 0)};
      while (!pending.empty()) {
        if (!b::Spend(checks, 1)) return std::nullopt;
        const auto part = pending.back();
        pending.pop_back();
        const auto& box = part.uv.box;
        const auto low = std::min({box[0].low, part.a[0], part.c[0]}),
                   high = std::max({box[0].high, part.a[0], part.c[0]});
        if (p[0] < low || p[0] > high || box[1].high < p[1]) continue;
        if (box[1].low > p[1]) {
          if ((part.a[0] > p[0]) != (part.c[0] > p[0])) odd = !odd;
          continue;
        }
        if (part.p.depth >= 40) return std::nullopt;
        auto [left, right] = SplitSegment(s, part);
        left.a = part.a;
        right.c = part.c;
        pending.push_back(left);
        pending.push_back(right);
      }
    }
  }
  return odd;
}
Result<bool> SeparateLoops(const Surface& s, const RegionLoop& x,
                           const RegionLoop& y, double uv_tolerance,
                           uint64_t& checks) {
  const bool torus = s.kind == Surface::Kind::kTorus;
  const auto turns = [](I a, I c) {
    return std::pair{
        static_cast<int>(std::floor((a.low - c.high) / (2 * kPi))),
        static_cast<int>(std::ceil((a.high - c.low) / (2 * kPi)))};
  };
  const BoxTree first(x.segments), second(y.segments);
  const auto [u0, u1] = turns(x.box[0], y.box[0]);
  const auto [v0, v1] = torus ? turns(x.box[1], y.box[1]) : std::pair{0, 0};
  for (int u = u0; u <= u1; ++u)
    for (int v = v0; v <= v1; ++v) {
      const auto separate = VisitClosePairs(
          s, first, second, u, v, uv_tolerance, checks,
          [&](std::size_t i, std::size_t j) -> Result<bool> {
            if (CertifySeparate(s, x.segments[i], Shifted(y.segments[j], u, v),
                                uv_tolerance, checks))
              return Result<bool>::Ok(true);
            return Result<bool>::Err(
                checks < 8 ? Limit()
                           : Failure("Analytic region loops intersect or are "
                                     "too close"));
          });
      if (!separate.ok()) return separate;
    }
  return Result<bool>::Ok(true);
}
}  // namespace
Result<AnalyticRegion> ValidateAnalyticRegion(
    std::span<const std::vector<PlanarCurve>> loops,
    const GeometryPayload& payload, bool natural_sense, Vector3 volume_origin,
    double tolerance, uint64_t& checks, const EllipticRing* ring) {
  using Return = Result<AnalyticRegion>;
  if (!std::isfinite(tolerance) || tolerance <= 0 || loops.empty())
    return Return::Err(
        Failure("Analytic region needs finite positive tolerance and loops"));
  const auto prepared =
      ReadSurface(ring ? GeometryPayload{ring->torus} : payload, volume_origin,
                  tolerance, ring);
  if (!prepared.ok()) return Return::Err(prepared.error());
  const auto& s = prepared.value();
  const bool torus = s.kind == Surface::Kind::kTorus;
  const double uv_tolerance = 4 * tolerance;
  std::vector<RegionLoop> region;
  std::vector<std::size_t> bands;
  std::optional<std::size_t> outer;
  for (const auto& curves : loops) {
    auto built = Segments(curves, s, tolerance, checks);
    if (!built.ok()) return Return::Err(built.error());
    RegionLoop loop;
    loop.segments = std::move(built).value();
    const auto first = loop.segments.front().a, last = loop.segments.back().c;
    loop.winding =
        static_cast<int>(std::lround((last[0] - first[0]) / (2 * kPi)));
    if (torus)
      loop.winding_v =
          static_cast<int>(std::lround((last[1] - first[1]) / (2 * kPi)));
    const auto begin = Scaled(s, std::array<long double, 2>{
                                     first[0] + loop.winding * 2 * kPi,
                                     first[1] + loop.winding_v * 2 * kPi}),
               end = Scaled(s, last);
    if (std::hypot(begin[0] - end[0], begin[1] - end[1]) > uv_tolerance ||
        std::abs(loop.winding) + std::abs(loop.winding_v) > 1)
      return Return::Err(
          Failure("Analytic region loop does not close in its chart"));
    // Narrow loops need shorter segments before their winding is certain.
    for (unsigned refinement = 0;; ++refinement) {
      loop.area2 = loop.area_error = 0;
      loop.box = loop.segments.front().uv.box;
      for (const auto& p : loop.segments) {
        for (unsigned k = 0; k < 2; ++k)
          loop.box[k] = Hull(loop.box[k], p.uv.box[k]);
        loop.area2 += (p.a[0] - first[0]) * (p.c[1] - first[1]) -
                      (p.a[1] - first[1]) * (p.c[0] - first[0]);
        loop.area_error += 2 * (p.uv.box[0].high - p.uv.box[0].low) *
                           (p.uv.box[1].high - p.uv.box[1].low);
      }
      if (loop.winding || loop.winding_v ||
          std::abs(loop.area2) > loop.area_error ||
          refinement == 8)
        break;
      if (!b::Spend(checks, 32 * loop.segments.size()))
        return Return::Err(Limit());
      std::vector<Segment> refined;
      refined.reserve(2 * loop.segments.size());
      for (const auto& p : loop.segments) {
        const auto [left, right] = SplitSegment(s, p);
        refined.push_back(left);
        refined.push_back(right);
      }
      loop.segments = std::move(refined);
    }
    if (loop.box[0].high - loop.box[0].low >= 4 * kPi ||
        (torus && loop.box[1].high - loop.box[1].low >= 4 * kPi))
      return Return::Err(
          Failure("Analytic region exceeds the periodic comparison domain"));
    if (s.kind == Surface::Kind::kCone &&
        b::Add(b::Exact(s.radius), b::Mul(b::Exact(s.slope), loop.box[1]))
                .low <= tolerance)
      return Return::Err(Failure("Analytic region reaches the cone apex"));
    if (s.kind == Surface::Kind::kSphere &&
        std::max(-loop.box[1].low, loop.box[1].high) >= .995L * s.radius)
      return Return::Err(
          Failure("Analytic region is too close to a pole of its chart"));
    const auto simple =
        ValidateLoop(s, loop.segments, uv_tolerance, checks, loop.winding,
                     loop.winding_v);
    if (!simple.ok()) return Return::Err(simple.error());
    if (loop.winding || loop.winding_v) {
      bands.push_back(region.size());
    } else {
      if (std::abs(loop.area2) <= loop.area_error)
        return Return::Err(
            Failure("Analytic region loop winding is unresolved"));
      if ((loop.area2 > 0) == natural_sense) {
        if (outer)
          return Return::Err(
              Failure("Analytic region has several enclosing loops"));
        outer = region.size();
      }
    }
    region.push_back(std::move(loop));
  }
  if (outer ? !bands.empty() : bands.size() != 2)
    return Return::Err(
        Failure("Analytic region needs one enclosing loop or two loops around "
                "its axis"));
  for (std::size_t i = 0; i < region.size(); ++i)
    for (std::size_t j = i + 1; j < region.size(); ++j) {
      const auto separate =
          SeparateLoops(s, region[i], region[j], uv_tolerance, checks);
      if (!separate.ok()) return Return::Err(separate.error());
    }
  // The loops are disjoint, so one point of a loop decides for all of it.
  const auto crosses_from = [&](std::size_t loop,
                                std::array<long double, 2> target)
      -> std::optional<bool> {
    if (!torus) return CrossesAbove(s, region[loop], target, checks);
    bool odd = false;
    const auto& box = region[loop].box[1];
    const auto first = static_cast<int>(
                   std::floor((box.low - target[1]) / (2 * kPi))),
               last = static_cast<int>(
                   std::ceil((box.high - target[1]) / (2 * kPi)));
    for (int turn = first; turn <= last; ++turn) {
      const auto value = CrossesAbove(
          s, region[loop], {target[0], target[1] + turn * 2 * kPi}, checks);
      if (!value) return std::nullopt;
      odd = odd || *value;
    }
    return odd;
  };
  const auto crosses = [&](std::size_t loop, std::size_t point, bool expected) {
    const auto& segments = region[point].segments;
    for (std::size_t i = 0; i < std::min<std::size_t>(segments.size(), 4);
         ++i) {
      const auto odd =
          crosses_from(loop, SplitSegment(s, segments[i]).first.c);
      if (odd) return *odd == expected;
    }
    return false;
  };
  std::size_t lower = 0, upper = 0;
  I closure{};
  if (!outer && torus && region[bands[0]].winding) {
    // The loops run around the axis in opposite directions. The region begins
    // at the lower one and ends where V first reaches the upper one. Only this
    // copy of the upper loop gives the flux: the potential is not periodic.
    lower = bands[0];
    upper = bands[1];
    if ((region[lower].winding > 0) != natural_sense) std::swap(lower, upper);
    if (region[lower].winding + region[upper].winding != 0)
      return Return::Err(
          Failure("Analytic ring band loops do not run in opposite "
                  "directions around the axis"));
    if (region.size() != 2)
      return Return::Err(Failure("Analytic ring bands with holes are not "
                                 "supported"));
    const auto shifted = [](RegionLoop loop, int turns) {
      const auto shift = b::Exact(2 * kPi * turns);
      for (auto& segment : loop.segments) {
        segment = Shifted(segment, 0, turns);
        // Integrate() takes the height of a circle from its piece.
        if (segment.p.fixed_v) segment.p.fixed_v = b::Add(*segment.p.fixed_v, shift);
      }
      loop.box[1] = b::Add(loop.box[1], shift);
      return loop;
    };
    const auto above = [&](const RegionLoop& loop, const RegionLoop& from) {
      for (std::size_t i = 0; i < std::min<std::size_t>(from.segments.size(), 4);
           ++i)
        if (const auto odd =
                CrossesAbove(s, loop, SplitSegment(s, from.segments[i]).first.c,
                             checks))
          return *odd;
      return false;
    };
    const auto next = shifted(region[lower], 1);
    const auto &a = region[lower].box[1], &c = region[upper].box[1];
    const auto first = static_cast<int>(
                   std::floor((a.low - c.high) / (2 * kPi))),
               last = static_cast<int>(
                   std::ceil((a.high + 2 * kPi - c.low) / (2 * kPi)));
    bool placed = false;
    for (int turns = first; turns <= last && !placed; ++turns) {
      auto copy = shifted(region[upper], turns);
      placed = above(copy, region[lower]) && above(next, copy);
      if (placed) region[upper] = std::move(copy);
    }
    if (!placed)
      return Return::Err(
          checks < 8 ? Limit()
                     : Failure("Analytic region is not a band between its "
                               "loops around the axis"));
  } else if (!outer && torus) {
    // The loops run around the tube in opposite directions, so exactly one of
    // the two pieces of the ring lies to the left of both. Its flux needs the
    // cut between the loops because the potential is not periodic in V.
    lower = bands[0];
    upper = bands[1];
    if ((region[upper].winding_v > 0) != natural_sense) std::swap(lower, upper);
    if (region[lower].winding_v == region[upper].winding_v)
      return Return::Err(
          Failure("Analytic ring band loops run in the same direction"));
    if (region.size() != 2)
      return Return::Err(Failure("Analytic ring bands with holes are not "
                                 "supported"));
    const auto &a = region[lower].box[0], &c = region[upper].box[0];
    const auto shift = std::floor((c.low - a.high) / (2 * kPi)) * 2 * kPi;
    if (a.high + shift >= c.low || a.low + shift + 2 * kPi <= c.high)
      return Return::Err(
          Failure("Analytic ring band loops overlap around the axis"));
    const auto from = b::Exact(region[lower].segments.front().a[0] + shift),
               to = b::Exact(region[upper].segments.front().a[0]);
    const auto turn = b::Mul(
        b::Exact(1.5L), b::Mul(b::Exact(s.major), b::Sub(to, from)));
    const auto moved =
        b::Mul(b::Exact(.5),
               b::Sub(b::Mul(s.displacement[0], b::Sub(Sin(to), Sin(from))),
                      b::Mul(s.displacement[1], b::Sub(Cos(to), Cos(from)))));
    closure = b::Mul(b::Mul(b::Exact(2 * kPi * s.radius), s.AxialRadius()),
                     b::Add(turn, moved));
  } else if (!outer) {
    lower = bands[0];
    upper = bands[1];
    if ((region[lower].winding > 0) != natural_sense) std::swap(lower, upper);
    // The region lies to the left of its loops.
    if (region[lower].winding == region[upper].winding ||
        !crosses(upper, lower, true) || !crosses(lower, upper, false))
      return Return::Err(
          checks < 8 ? Limit()
                     : Failure("Analytic region is not a band between its "
                               "loops around the axis"));
  }
  for (std::size_t i = 0; i < region.size(); ++i) {
    if (outer ? i == *outer : i == lower || i == upper) continue;
    bool valid = outer ? crosses(*outer, i, true)
                       : crosses(upper, i, true) && crosses(lower, i, false);
    for (std::size_t j = 0; j < region.size() && valid; ++j)
      if (j != i && (outer ? j != *outer : j != lower && j != upper))
        valid = crosses(j, i, false);
    if (!valid)
      return Return::Err(
          checks < 8 ? Limit()
                     : Failure("Analytic region holes are nested or outside"));
  }
  long double height = std::max<long double>(s.radius, tolerance);
  for (const auto& loop : region)
    height = std::max(
        {height, std::abs(loop.box[1].low), std::abs(loop.box[1].high)});
  const long double scale = torus ? s.major + s.radius : height;
  I flux = b::Mul(closure, b::Exact(natural_sense ? -1 : 1));
  if (s.offset != 0) {
    // (r - s) * |transverse displacement| * axial radius over one whole ring.
    const auto transverse =
        Sqrt(b::Add(Square(s.displacement[0]), Square(s.displacement[1])));
    const auto error =
        b::Mul(b::Mul(transverse, s.AxialRadius()),
               b::Mul(b::Div(s.Offset2(), b::Exact(2 * (s.major - s.radius))),
                      b::Exact(4 * kPi * kPi)));
    flux = b::Add(flux, b::Enclose(-error.high, error.high));
  }
  for (const auto& loop : region) {
    const auto part = Integrate(
        s, loop.segments, scale * scale * scale * 1e-3L / region.size(),
        checks);
    if (!part.ok()) return Return::Err(part.error());
    flux = b::Add(flux, part.value());
  }
  return Return::Ok(
      {{b::Mul(flux, b::Exact(natural_sense ? -2 : 2)), volume_origin}, outer});
}
Result<AnalyticPatch> ValidateAnalyticPatch(std::span<const PlanarCurve> curves,
                                            const GeometryPayload& payload,
                                            bool natural_sense,
                                            Vector3 volume_origin,
                                            double tolerance,
                                            uint64_t& checks) {
  using Return = Result<AnalyticPatch>;
  if (!std::isfinite(tolerance) || tolerance <= 0 || curves.empty())
    return Return::Err(
        Failure("Analytic trim needs finite positive tolerance and bounds"));
  const auto prepared = ReadSurface(payload, volume_origin, tolerance);
  if (!prepared.ok()) return Return::Err(prepared.error());
  const auto& s = prepared.value();
  const auto built = Segments(curves, s, tolerance, checks);
  if (!built.ok()) return Return::Err(built.error());
  const auto& segments = built.value();
  // Continuation chooses each angular lift once. A contractible patch must
  // close in this same chart; translated copies are checked separately.
  const auto first = segments.front().a, last = segments.back().c;
  const auto begin = Scaled(s, first), end = Scaled(s, last);
  const double uv_tolerance = 4 * tolerance;
  if (std::hypot(begin[0] - end[0], begin[1] - end[1]) > uv_tolerance)
    return Return::Err(Failure("Analytic trim winds around a periodic chart"));
  const auto simple = ValidateLoop(s, segments, uv_tolerance, checks);
  if (!simple.ok()) return Return::Err(simple.error());
  I urange = segments.front().uv.box[0], vrange = segments.front().uv.box[1];
  long double area2 = 0, error = 0;
  for (const auto& p : segments) {
    urange = Hull(urange, p.uv.box[0]);
    vrange = Hull(vrange, p.uv.box[1]);
    area2 += (p.a[0] - first[0]) * (p.c[1] - first[1]) -
             (p.a[1] - first[1]) * (p.c[0] - first[0]);
    error += 2 * (p.uv.box[0].high - p.uv.box[0].low) *
             (p.uv.box[1].high - p.uv.box[1].low);
  }
  if (urange.high - urange.low >= 4 * kPi ||
      (s.kind == Surface::Kind::kTorus && vrange.high - vrange.low >= 4 * kPi))
    return Return::Err(
        Failure("Analytic trim exceeds the periodic comparison domain"));
  if (s.kind == Surface::Kind::kCone &&
      b::Add(b::Exact(s.radius), b::Mul(b::Exact(s.slope), vrange)).low <=
          tolerance)
    return Return::Err(Failure("Analytic trim reaches the cone apex"));
  if ((natural_sense ? area2 : -area2) <= error)
    return Return::Err(
        Failure("Analytic trim winding is unresolved or reversed"));
  // Integration is used only to bound signed volume; STEP keeps the analytic
  // surface and the original (or separately certified recovered) edge curves.
  const long double scale =
      s.kind == Surface::Kind::kTorus
          ? s.major + s.radius
          : std::max({s.radius, s.major,
                      std::abs(static_cast<double>(vrange.low)),
                      std::abs(static_cast<double>(vrange.high)), tolerance});
  const auto flux =
      Integrate(s, segments, scale * scale * scale * 1e-3L, checks);
  if (!flux.ok()) return Return::Err(flux.error());
  const auto volume = b::Mul(flux.value(), b::Exact(natural_sense ? -2 : 2));
  return Return::Ok({volume, volume_origin});
}
}  // namespace openswstep::internal
