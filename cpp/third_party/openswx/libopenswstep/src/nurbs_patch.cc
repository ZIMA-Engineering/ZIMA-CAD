// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "nurbs_patch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "nurbs_wire.h"
#include "openparasolid/evaluate.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
using I = b::Interval;
using V = b::Vector;
ParseError Failure(const char* message) {
  return {ErrorCode::kUnsupportedFormat, 0, message};
}
ParseError Limit() {
  return {ErrorCode::kResourceLimit, 0,
          "Spline patch certificate work budget exhausted"};
}
Vector3 Sub(Vector3 a, Vector3 c) { return {a.x - c.x, a.y - c.y, a.z - c.z}; }
Vector3 Scale(Vector3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double Dot(Vector3 a, Vector3 c) { return a.x * c.x + a.y * c.y + a.z * c.z; }
double Length(Vector3 a) { return std::hypot(a.x, a.y, a.z); }
I Hull(I a, I c) { return {std::min(a.low, c.low), std::max(a.high, c.high)}; }

// --- Parameter rectangles -------------------------------------------------
// Reuses the certified curve restriction for each row or column of the net.
Result<NurbsSurfaceGeometry> RestrictAxis(const NurbsSurfaceGeometry& s,
                                          bool along_u, double low, double high,
                                          uint64_t& checks) {
  using Return = Result<NurbsSurfaceGeometry>;
  const auto& axis = along_u ? s.u : s.v;
  const std::size_t dimension = s.controls.dimension,
                    count = axis.control_count,
                    lines = along_u ? s.v.control_count : s.u.control_count;
  NurbsCurveGeometry line;
  line.axis = axis;
  line.axis.periodic = line.axis.closed = false;
  line.controls.rational = s.controls.rational;
  line.controls.dimension = s.controls.dimension;
  std::vector<NurbsCurveGeometry> parts;
  parts.reserve(lines);
  for (std::size_t j = 0; j < lines; ++j) {
    line.controls.values.clear();
    for (std::size_t i = 0; i < count; ++i) {
      const auto at = dimension * (along_u ? i * lines + j : j * count + i);
      line.controls.values.insert(line.controls.values.end(),
                                  s.controls.values.begin() + at,
                                  s.controls.values.begin() + at + dimension);
    }
    auto part = RestrictNurbsWire(line, low, high, checks);
    if (!part.ok()) return Return::Err(part.error());
    parts.push_back(std::move(part).value());
  }
  auto out = s;
  auto& result = along_u ? out.u : out.v;
  result = parts.front().axis;
  const std::size_t size = result.control_count;
  out.surface_form = 0;
  out.controls.values.assign(size * lines * dimension, 0);
  for (std::size_t j = 0; j < lines; ++j)
    for (std::size_t i = 0; i < size; ++i)
      std::copy_n(parts[j].controls.values.begin() + i * dimension, dimension,
                  out.controls.values.begin() +
                      dimension * (along_u ? i * lines + j : j * size + i));
  return Return::Ok(std::move(out));
}
using Rectangle = std::array<double, 4>;  // u0, u1, v0, v1
Result<NurbsSurfaceGeometry> Restrict(const NurbsSurfaceGeometry& s,
                                      const Rectangle& r, uint64_t& checks) {
  const auto part = RestrictAxis(s, true, r[0], r[1], checks);
  if (!part.ok()) return part;
  return RestrictAxis(part.value(), false, r[2], r[3], checks);
}
// Files store knots like 6/16 with a rounding error. A cut just beside a knot
// would leave a span of almost no length and useless derivative bounds.
double Snap(const SplineAxis& axis, double at) {
  for (const double knot : axis.knots)
    if (std::abs(at - knot) <= 1e-12 * (axis.knots.back() - axis.knots.front()))
      return knot;
  return at;
}
// Boundary of a clamped patch: 0 at v0, 1 at u1, 2 at v1, 3 at u0.
NurbsCurveGeometry Side(const NurbsSurfaceGeometry& s, unsigned side) {
  const bool along_u = side % 2 == 0;
  NurbsCurveGeometry out;
  out.axis = along_u ? s.u : s.v;
  out.controls.rational = s.controls.rational;
  out.controls.dimension = s.controls.dimension;
  const std::size_t rows = s.u.control_count, columns = s.v.control_count,
                    dimension = s.controls.dimension;
  for (std::size_t k = 0; k < (along_u ? rows : columns); ++k) {
    const auto i = along_u ? k : side == 1 ? rows - 1 : 0;
    const auto j = along_u ? (side == 2 ? columns - 1 : 0) : k;
    const auto at = s.controls.values.begin() + (i * columns + j) * dimension;
    out.controls.values.insert(out.controls.values.end(), at, at + dimension);
  }
  return out;
}

// Removes the first or last knot span of a linear axis if the surface stops
// there: such spans are rounding errors of a file. Every point moves by less
// than `allowance`.
NurbsSurfaceGeometry WithoutStops(NurbsSurfaceGeometry s, bool along_u,
                                  double allowance) {
  auto& axis = along_u ? s.u : s.v;
  auto& values = s.controls.values;
  for (const bool lower : {true, false}) {
    const std::size_t count = axis.control_count,
                      lines = along_u ? s.v.control_count : s.u.control_count;
    if (axis.degree != 1 || count < 3 || axis.knots.size() != count ||
        s.controls.rational)
      return s;
    const auto index = [&](std::size_t line, std::size_t i) {
      return 3 * (along_u ? i * lines + line : line * count + i);
    };
    const auto at = [&](std::size_t line, std::size_t i) {
      const auto* p = &values[index(line, i)];
      return Vector3{p[0], p[1], p[2]};
    };
    const std::size_t end = lower ? 0 : count - 1, near = lower ? 1 : count - 2,
                      far = lower ? 2 : count - 3;
    const double share = (axis.knots[near] - axis.knots[end]) /
                         (axis.knots[far] - axis.knots[end]);
    bool stops = true;
    for (std::size_t line = 0; line < lines && stops; ++line)
      stops = Length(Sub(at(line, near), at(line, end))) +
                  share * Length(Sub(at(line, far), at(line, end))) <=
              allowance;
    if (!stops) continue;
    std::vector<double> kept;
    for (std::size_t k = 0; k < values.size(); k += 3) {
      const auto i = along_u ? k / 3 / lines : k / 3 % count;
      if (i != near)
        kept.insert(kept.end(), {values[k], values[k + 1], values[k + 2]});
    }
    values = std::move(kept);
    axis.knots.erase(axis.knots.begin() + static_cast<std::ptrdiff_t>(near));
    axis.multiplicities.erase(axis.multiplicities.begin() +
                              static_cast<std::ptrdiff_t>(near));
    --axis.control_count;
  }
  return s;
}
// --- Edges along parameter lines ------------------------------------------
std::vector<Vector3> Points(const NurbsCurveGeometry& c, bool reverse) {
  std::vector<Vector3> out;
  const std::size_t dimension = c.controls.dimension;
  for (std::size_t i = 0; i < c.axis.control_count; ++i) {
    const auto* p = &c.controls.values[i * dimension];
    const double w = c.controls.rational ? p[3] : 1;
    out.push_back({p[0] / w, p[1] / w, p[2] / w});
  }
  if (reverse) std::reverse(out.begin(), out.end());
  return out;
}
// Points whose convex hull contains the curve between two parameters.
Result<std::vector<Vector3>> ControlPoints(const GeometryPayload& curve,
                                           double from, double to,
                                           uint64_t& checks) {
  using Return = Result<std::vector<Vector3>>;
  if (const auto* spline = std::get_if<NurbsCurveGeometry>(&curve)) {
    const auto part = RestrictNurbsWire(*spline, from, to, checks);
    if (!part.ok()) return Return::Err(part.error());
    return Return::Ok(Points(part.value(), from > to));
  }
  const auto* circle = std::get_if<CircleGeometry>(&curve);
  const auto* ellipse = std::get_if<EllipseGeometry>(&curve);
  if (!circle && !ellipse && !std::holds_alternative<LineGeometry>(curve))
    return Return::Err(Failure("Spline patch edge basis is unsupported"));
  const auto first = EvaluateCurve(curve, from),
             last = EvaluateCurve(curve, to);
  if (!first.ok()) return Return::Err(first.error());
  if (!last.ok()) return Return::Err(last.error());
  std::vector<Vector3> out{first.value().position, last.value().position};
  if (circle || ellipse) {
    if (std::abs(to - from) > 2)
      return Return::Err(Failure("Spline patch conic piece is too long"));
    const auto middle = EvaluateCurve(curve, std::midpoint(from, to));
    if (!middle.ok()) return Return::Err(middle.error());
    const auto center = circle ? circle->center : ellipse->center;
    const auto d = Scale(Sub(middle.value().position, center),
                         1 / std::cos((to - from) / 2));
    out.insert(out.begin() + 1,
               {center.x + d.x, center.y + d.y, center.z + d.z});
  }
  return Return::Ok(std::move(out));
}
// The curve runs through a tube around its chord and advances along it. If the
// ends of two such pieces are at most E apart, the pieces are at most E plus
// both tube radii apart, because the distance of the chords is largest at an
// end.
bool InTube(const std::vector<Vector3>& points, Vector3 origin, Vector3 axis,
            double radius) {
  long double before = -b::kInfinity;
  for (const auto& p : points) {
    const auto d = b::Diff(p, origin);
    const auto along = b::Dot(d, b::Vec(axis));
    if (along.low <= before) return false;
    before = along.high;
    if (b::Length(b::Cross(d, b::Vec(axis))) > radius) return false;
  }
  return true;
}
// Whether every point of a piece of `curve` is closer than `distance` to one of
// the points. Its control points enclose the piece.
Result<bool> StaysNear(const GeometryPayload& curve, double from, double to,
                       const std::vector<Vector3>& points, double distance,
                       uint64_t& checks, unsigned depth = 0) {
  using Return = Result<bool>;
  constexpr unsigned kMaxDepth = 6;
  if (!b::Spend(checks, 64)) return Return::Err(Limit());
  const auto controls = ControlPoints(curve, from, to, checks);
  if (!controls.ok()) return Return::Err(controls.error());
  const auto& hull = controls.value();
  if (std::any_of(points.begin(), points.end(), [&](const Vector3& point) {
        return std::all_of(hull.begin(), hull.end(), [&](const Vector3& p) {
          return b::Length(b::Diff(p, point)) < distance;
        });
      }))
    return Return::Ok(true);
  const double middle = std::midpoint(from, to);
  if (depth == kMaxDepth || middle == from || middle == to)
    return Return::Ok(false);
  const auto first =
      StaysNear(curve, from, middle, points, distance, checks, depth + 1);
  if (!first.ok() || !first.value()) return first;
  return StaysNear(curve, middle, to, points, distance, checks, depth + 1);
}
// Pieces that are shorter than the tolerance can turn back, for example at the
// end of a fitted curve. Each one must stay near the points of the other.
Result<bool> AreNear(const GeometryPayload& x, double a, double e,
                     const GeometryPayload& y, double c, double d,
                     double distance, uint64_t& checks) {
  using Return = Result<bool>;
  constexpr unsigned kPoints = 8;
  if (!b::Spend(checks, 64 * kPoints)) return Return::Err(Limit());
  std::vector<Vector3> on_x, on_y;
  for (unsigned i = 0; i <= kPoints; ++i) {
    const double part = static_cast<double>(i) / kPoints;
    const auto p = EvaluateCurve(x, i == kPoints ? e : std::lerp(a, e, part)),
               q = EvaluateCurve(y, i == kPoints ? d : std::lerp(c, d, part));
    if (!p.ok()) return Return::Err(p.error());
    if (!q.ok()) return Return::Err(q.error());
    on_x.push_back(p.value().position);
    on_y.push_back(q.value().position);
  }
  const auto near = StaysNear(x, a, e, on_y, distance, checks);
  if (!near.ok() || !near.value()) return near;
  return StaysNear(y, c, d, on_x, distance, checks);
}
Result<bool> FollowsSide(const PlanarCurve& edge,
                         const NurbsCurveGeometry& side, bool reverse,
                         double tolerance, uint64_t& checks) {
  using Return = Result<bool>;
  struct Piece {
    double a, b;  // edge parameters
    double c, d;  // side parameters
    unsigned depth;
  };
  const double low = side.axis.knots.front(), high = side.axis.knots.back();
  // Coarse pieces first, so that curves that are apart are found early.
  std::deque<Piece> pending{
      {edge.start, edge.end, reverse ? high : low, reverse ? low : high, 0}};
  const bool conic = std::holds_alternative<CircleGeometry>(*edge.geometry) ||
                     std::holds_alternative<EllipseGeometry>(*edge.geometry);
  while (!pending.empty()) {
    if (!b::Spend(checks, 64)) return Return::Err(Limit());
    const auto piece = pending.front();
    pending.pop_front();
    const auto first = EvaluateCurve(*edge.geometry, piece.a),
               last = EvaluateCurve(*edge.geometry, piece.b),
               start = EvaluateCurve(side, piece.c),
               stop = EvaluateCurve(side, piece.d);
    for (const auto* value : {&first, &last, &start, &stop})
      if (!value->ok()) return Return::Err(value->error());
    const auto p = first.value().position, q = last.value().position;
    const auto s = start.value().position, t = stop.value().position;
    const double apart = std::max(Length(Sub(p, s)), Length(Sub(q, t)));
    if (!(apart < tolerance))
      return Return::Err(
          Failure("Spline patch edge leaves its parameter line"));
    const auto chord = Sub(q, p), other = Sub(t, s);
    const double length = Length(chord), width = Length(other);
    // The control triangle of a conic needs less than half a turn.
    if (!conic || std::abs(piece.b - piece.a) < 2) {
      const auto x = ControlPoints(*edge.geometry, piece.a, piece.b, checks);
      if (!x.ok()) return Return::Err(x.error());
      const auto y = ControlPoints(side, piece.c, piece.d, checks);
      if (!y.ok()) return Return::Err(y.error());
      // A little less than half of the rest covers the rounding of both chords.
      const double radius = (tolerance - apart) * .49;
      if (length > 0 && width > 0 && std::isfinite(length + width) &&
          Dot(chord, other) > 0 &&
          InTube(x.value(), p, Scale(chord, 1 / length), radius) &&
          InTube(y.value(), s, Scale(other, 1 / width), radius))
        continue;
      if (length <= tolerance && width <= tolerance) {
        const auto near = AreNear(*edge.geometry, piece.a, piece.b, side,
                                  piece.c, piece.d, tolerance, checks);
        if (!near.ok()) return near;
        if (near.value()) continue;
      }
    }
    if (piece.depth >= 24 || length <= tolerance)
      return Return::Err(
          Failure("Spline patch edge is not a regular parameter line"));
    // Find the side point next to the middle of the edge piece.
    const double middle = std::midpoint(piece.a, piece.b);
    const auto target = EvaluateCurve(*edge.geometry, middle);
    if (!target.ok()) return Return::Err(target.error());
    const auto direction = target.value().first_derivative;
    const double sign = piece.b > piece.a ? 1 : -1;
    double near = piece.c, far = piece.d, at = std::midpoint(near, far);
    // Newton steps, or bisection where they leave the bracket or are slow.
    for (unsigned step = 0; step < 80; ++step) {
      if (at == near || at == far) break;
      const auto value = EvaluateCurve(side, at);
      if (!value.ok()) return Return::Err(value.error());
      const double beyond =
          Dot(Sub(value.value().position, target.value().position), direction);
      (sign * beyond < 0 ? near : far) = at;
      const double next =
          at - beyond / Dot(value.value().first_derivative, direction);
      if (std::abs(next - at) <= 1e-15 * (high - low)) {
        near = far = at;
        break;
      }
      const bool inside = (next - near) * (far - next) > 0;
      at = inside && step % 8 != 7 ? next : std::midpoint(near, far);
    }
    const double snapped = Snap(side.axis, near);
    if ((snapped - piece.c) * (piece.d - snapped) > 0) near = far = snapped;
    if (!b::Spend(checks, 128)) return Return::Err(Limit());
    if (near == piece.c || far == piece.d)
      return Return::Err(
          Failure("Spline patch edge is not a regular parameter line"));
    pending.push_back({piece.a, middle, piece.c, near, piece.depth + 1});
    pending.push_back({middle, piece.b, near, piece.d, piece.depth + 1});
  }
  return Return::Ok(true);
}

// --- Tensor product polynomials -------------------------------------------
// Bernstein coefficients of one tensor product polynomial.
struct Tensor {
  unsigned p = 0, q = 0;
  std::vector<I> c;
  Tensor(unsigned degree_u, unsigned degree_v)
      : p(degree_u), q(degree_v), c((degree_u + 1) * (degree_v + 1)) {}
  I& At(unsigned i, unsigned j) { return c[i * (q + 1) + j]; }
  const I& At(unsigned i, unsigned j) const { return c[i * (q + 1) + j]; }
};
long double Choose(unsigned n, unsigned k) {
  long double out = 1;
  for (unsigned i = 1; i <= k; ++i) out = out * (n + 1 - i) / i;
  return out;
}
Tensor Product(const Tensor& a, const Tensor& c) {
  // With the binomials as factors, the coefficients multiply like those of
  // power series. Binomials of these degrees are exact in long double.
  const auto binomial = [](const Tensor& t, unsigned i, unsigned j) {
    return b::Exact(Choose(t.p, i) * Choose(t.q, j));
  };
  const auto scaled = [&](const Tensor& t) {
    Tensor out(t.p, t.q);
    for (unsigned i = 0; i <= t.p; ++i)
      for (unsigned j = 0; j <= t.q; ++j)
        out.At(i, j) = b::Mul(t.At(i, j), binomial(t, i, j));
    return out;
  };
  const auto x = scaled(a), y = scaled(c);
  Tensor out(a.p + c.p, a.q + c.q);
  for (unsigned i = 0; i <= a.p; ++i)
    for (unsigned k = 0; k <= c.p; ++k)
      for (unsigned j = 0; j <= a.q; ++j)
        for (unsigned l = 0; l <= c.q; ++l) {
          auto& sum = out.At(i + k, j + l);
          sum = b::Add(sum, b::Mul(x.At(i, j), y.At(k, l)));
        }
  for (unsigned i = 0; i <= out.p; ++i)
    for (unsigned j = 0; j <= out.q; ++j)
      out.At(i, j) = b::Div(out.At(i, j), binomial(out, i, j));
  return out;
}
void Accumulate(Tensor& a, const Tensor& c, bool subtract) {
  for (std::size_t i = 0; i < a.c.size(); ++i)
    a.c[i] = subtract ? b::Sub(a.c[i], c.c[i]) : b::Add(a.c[i], c.c[i]);
}
Tensor DerivativeU(const Tensor& a) {
  Tensor out(a.p - 1, a.q);
  for (unsigned i = 0; i < a.p; ++i)
    for (unsigned j = 0; j <= a.q; ++j)
      out.At(i, j) = b::Mul(b::Exact(a.p), b::Sub(a.At(i + 1, j), a.At(i, j)));
  return out;
}
Tensor DerivativeV(const Tensor& a) {
  Tensor out(a.p, a.q - 1);
  for (unsigned i = 0; i <= a.p; ++i)
    for (unsigned j = 0; j < a.q; ++j)
      out.At(i, j) = b::Mul(b::Exact(a.q), b::Sub(a.At(i, j + 1), a.At(i, j)));
  return out;
}
// --- Injectivity ----------------------------------------------------------
struct Jet {
  V p, u, v;
};
// Homogeneous coordinates of one Bezier patch relative to the origin.
struct Homogeneous {
  std::vector<Tensor> h;
  Tensor w;
};
Homogeneous Relative(const NurbsSurfaceGeometry& bezier, Vector3 origin) {
  const unsigned p = bezier.u.degree, q = bezier.v.degree;
  Homogeneous out{std::vector<Tensor>(3, Tensor(p, q)), Tensor(p, q)};
  const std::array<double, 3> o{origin.x, origin.y, origin.z};
  for (unsigned i = 0; i <= p; ++i)
    for (unsigned j = 0; j <= q; ++j) {
      const auto* at =
          &bezier.controls
               .values[(i * (q + 1) + j) * bezier.controls.dimension];
      out.w.At(i, j) = b::Exact(bezier.controls.rational ? at[3] : 1);
      for (unsigned k = 0; k < 3; ++k)
        out.h[k].At(i, j) =
            b::Sub(b::Exact(at[k]), b::Mul(b::Exact(o[k]), out.w.At(i, j)));
    }
  return out;
}
I Range(const Tensor& t) {
  I out = t.c.front();
  for (const auto x : t.c) out = Hull(out, x);
  return out;
}
// Bounds of the position and both derivatives over a clamped patch.
// Bounds of a quotient. With positive coefficients of the denominator, it lies
// between the quotients of the coefficients, once both have the same degree.
I Ratio(const Tensor& numerator, const Tensor& denominator) {
  const auto range = Range(denominator);
  if (!(range.low > 0)) return b::Div(Range(numerator), range);
  Tensor one(denominator.p - numerator.p, denominator.q - numerator.q);
  std::fill(one.c.begin(), one.c.end(), b::Exact(1));
  const auto raised = one.c.size() == 1 ? numerator : Product(numerator, one);
  I out{b::kInfinity, -b::kInfinity};
  for (std::size_t i = 0; i < raised.c.size(); ++i)
    out = Hull(out, b::Div(raised.c[i], denominator.c[i]));
  return out;
}
Result<Jet> Enclose(const NurbsSurfaceGeometry& s, Vector3 origin,
                    uint64_t& checks) {
  using Return = Result<Jet>;
  const I none{b::kInfinity, -b::kInfinity};
  Jet out{{none, none, none}, {none, none, none}, {none, none, none}};
  for (std::size_t i = 0; i + 1 < s.u.knots.size(); ++i) {
    const auto strip =
        RestrictAxis(s, true, s.u.knots[i], s.u.knots[i + 1], checks);
    if (!strip.ok()) return Return::Err(strip.error());
    for (std::size_t j = 0; j + 1 < s.v.knots.size(); ++j) {
      const auto bezier = RestrictAxis(strip.value(), false, s.v.knots[j],
                                       s.v.knots[j + 1], checks);
      if (!bezier.ok()) return Return::Err(bezier.error());
      if (!b::Spend(checks, 64)) return Return::Err(Limit());
      const auto [h, w] = Relative(bezier.value(), origin);
      const auto square = Product(w, w);
      const auto du =
                     b::Sub(b::Exact(s.u.knots[i + 1]), b::Exact(s.u.knots[i])),
                 dv =
                     b::Sub(b::Exact(s.v.knots[j + 1]), b::Exact(s.v.knots[j]));
      for (unsigned k = 0; k < 3; ++k) {
        out.p[k] = Hull(out.p[k], Ratio(h[k], w));
        const auto hu = DerivativeU(h[k]), hv = DerivativeV(h[k]);
        if (!s.controls.rational) {
          out.u[k] = Hull(out.u[k], b::Div(Range(hu), du));
          out.v[k] = Hull(out.v[k], b::Div(Range(hv), dv));
          continue;
        }
        // The products let common changes of position and weight cancel.
        auto nu = Product(hu, w), nv = Product(hv, w);
        Accumulate(nu, Product(h[k], DerivativeU(w)), true);
        Accumulate(nv, Product(h[k], DerivativeV(w)), true);
        out.u[k] = Hull(out.u[k], b::Div(Ratio(nu, square), du));
        out.v[k] = Hull(out.v[k], b::Div(Ratio(nv, square), dv));
      }
    }
  }
  return Return::Ok(out);
}
struct Cell {
  Jet jet;
  Vector3 center, du, dv;
};
// The patch is split into cells. Two cells are either separated by a plane, or
// the projection of their common parameter rectangle to a plane, followed by a
// fixed linear map, has a Jacobian with a positive definite symmetric part
// everywhere. Such a map is injective on a convex domain.
// With `closed_u`, rectangles may also lie across the seam. They are convex
// parts of the unrolled domain.
Result<bool> Injective(const NurbsSurfaceGeometry& s, const Rectangle& r,
                       uint64_t& checks, bool closed_u = false) {
  using Return = Result<bool>;
  constexpr std::array<std::array<unsigned, 2>, 13> kOpenGrids{{{4, 4},
                                                                {8, 4},
                                                                {4, 8},
                                                                {16, 4},
                                                                {4, 16},
                                                                {16, 16},
                                                                {32, 4},
                                                                {4, 32},
                                                                {64, 4},
                                                                {4, 64},
                                                                {32, 32},
                                                                {128, 4},
                                                                {4, 128}}};
  // A turn needs several cells that see less than half of it.
  constexpr std::array<std::array<unsigned, 2>, 4> kClosedGrids{
      {{8, 8}, {16, 16}, {16, 64}, {16, 128}}};
  const auto grids =
      closed_u ? std::span<const std::array<unsigned, 2>>(kClosedGrids)
               : std::span<const std::array<unsigned, 2>>(kOpenGrids);
  const auto origin = Points(Side(s, 0), false).front();
  for (const auto& [nu, nv] : grids) {
    std::vector<Cell> cells;
    cells.reserve(std::size_t{nu} * nv);
    const auto edge = [](const SplineAxis& axis, double low, double high,
                         unsigned i, unsigned n) {
      return i == n
                 ? high
                 : Snap(axis, std::lerp(low, high, static_cast<double>(i) / n));
    };
    bool resolved = true;
    for (unsigned i = 0; i < nu; ++i) {
      const auto strip = RestrictAxis(s, true, edge(s.u, r[0], r[1], i, nu),
                                      edge(s.u, r[0], r[1], i + 1, nu), checks);
      if (!strip.ok()) return Return::Err(strip.error());
      for (unsigned j = 0; j < nv; ++j) {
        const auto part =
            RestrictAxis(strip.value(), false, edge(s.v, r[2], r[3], j, nv),
                         edge(s.v, r[2], r[3], j + 1, nv), checks);
        if (!part.ok()) return Return::Err(part.error());
        if (!b::Spend(checks, part.value().controls.values.size()))
          return Return::Err(Limit());
        const auto jet = Enclose(part.value(), origin, checks);
        if (!jet.ok()) return Return::Err(jet.error());
        Cell cell{jet.value(), {}, {}, {}};
        for (unsigned k = 0; k < 3; ++k)
          resolved = resolved && b::Valid(cell.jet.p[k]) &&
                     b::Valid(cell.jet.u[k]) && b::Valid(cell.jet.v[k]);
        const auto middle = [](const V& v) {
          return Vector3{
              static_cast<double>(std::midpoint(v[0].low, v[0].high)),
              static_cast<double>(std::midpoint(v[1].low, v[1].high)),
              static_cast<double>(std::midpoint(v[2].low, v[2].high))};
        };
        if (resolved) {
          cell.center = middle(cell.jet.p);
          cell.du = middle(cell.jet.u);
          cell.dv = middle(cell.jet.v);
        }
        cells.push_back(std::move(cell));
      }
    }
    if (!resolved) continue;
    const auto separated = [](const Cell& x, const Cell& y) {
      const auto gap = Sub(y.center, x.center);
      // The part of a tangent across the other one separates oblique strips.
      const auto across = [](Vector3 a, Vector3 c) {
        const double square = Dot(c, c);
        return square > 0 ? Sub(a, Scale(c, Dot(a, c) / square)) : a;
      };
      for (const Vector3 axis :
           {Vector3{1, 0, 0}, Vector3{0, 1, 0}, Vector3{0, 0, 1}, gap, x.du,
            x.dv, y.du, y.dv, across(x.du, x.dv), across(x.dv, x.du),
            across(y.du, y.dv), across(y.dv, y.du)}) {
        const auto p = b::Dot(x.jet.p, b::Vec(axis)),
                   q = b::Dot(y.jet.p, b::Vec(axis));
        if (p.high < q.low || q.high < p.low) return true;
      }
      return false;
    };
    const auto monotone = [&](unsigned i0, unsigned j0, unsigned i1,
                              unsigned j1) {
      // Average tangents of the rectangle give the plane and the linear map.
      Vector3 du{}, dv{};
      for (unsigned i = i0; i <= i1; ++i)
        for (unsigned j = j0; j <= j1; ++j) {
          const auto& c = cells[std::size_t{i % nu} * nv + j];
          du = {du.x + c.du.x, du.y + c.du.y, du.z + c.du.z};
          dv = {dv.x + c.dv.x, dv.y + c.dv.y, dv.z + c.dv.z};
        }
      const double aa = Dot(du, du), ab = Dot(du, dv), bb = Dot(dv, dv),
                   determinant = aa * bb - ab * ab;
      if (!std::isfinite(determinant) || determinant <= 1e-12 * aa * bb)
        return false;
      // Dual basis, scaled so that both parameters weigh the same.
      const double scale = std::sqrt(aa / bb);
      const auto eu =
          Sub(Scale(du, bb / determinant), Scale(dv, ab / determinant));
      const auto ev =
          Scale(Sub(Scale(dv, aa / determinant), Scale(du, ab / determinant)),
                1 / scale);
      for (unsigned i = i0; i <= i1; ++i)
        for (unsigned j = j0; j <= j1; ++j) {
          const auto& c = cells[std::size_t{i % nu} * nv + j].jet;
          const auto m00 = b::Dot(c.u, b::Vec(eu)),
                     m01 = b::Mul(b::Dot(c.v, b::Vec(eu)), b::Exact(scale)),
                     m10 = b::Dot(c.u, b::Vec(ev)),
                     m11 = b::Mul(b::Dot(c.v, b::Vec(ev)), b::Exact(scale));
          if (!b::Valid(m00) || !b::Valid(m11) || m00.low <= 0 || m11.low <= 0)
            return false;
          const auto mixed = b::Add(m01, m10);
          const auto bound =
              std::max(std::abs(mixed.low), std::abs(mixed.high));
          if (!b::Valid(mixed) || bound * bound >= 4 * m00.low * m11.low)
            return false;
        }
      return true;
    };
    // Rectangles of cells whose hulls cannot be separated.
    bool valid = true;
    for (std::size_t a = 0; a < cells.size() && valid; ++a)
      for (std::size_t c = a; c < cells.size() && valid; ++c) {
        if (!b::Spend(checks, 4)) return Return::Err(Limit());
        auto i0 = static_cast<unsigned>(a / nv),
             i1 = static_cast<unsigned>(c / nv);
        // The shorter way between the cells can cross the seam.
        if (closed_u && 2 * (i1 - i0) > nu) i0 = std::exchange(i1, i0 + nu);
        const auto ja = static_cast<unsigned>(a % nv),
                   jc = static_cast<unsigned>(c % nv);
        const auto j0 = std::min(ja, jc), j1 = std::max(ja, jc);
        if (i1 > i0 + 1 || j1 > j0 + 1)
          if (separated(cells[a], cells[c])) continue;
        if (!b::Spend(checks, 16 * std::uint64_t{i1 - i0 + 1} * (j1 - j0 + 1)))
          return Return::Err(Limit());
        valid = monotone(i0, j0, i1, j1);
      }
    if (valid) return Return::Ok(true);
  }
  return Return::Err(
      Failure("Spline patch is not certified as regular and simple"));
}

// One side collapses to a point. If the patch consists of straight generators
// from there, all sections between the point and the other side are scaled
// copies of each other. Then the patch is simple if a part of it that ends
// before the point is simple.
Result<Rectangle> WithoutApex(const NurbsSurfaceGeometry& s, unsigned apex_side,
                              const Rectangle& r, double tolerance) {
  using Return = Result<Rectangle>;
  const bool along_u = apex_side % 2 == 0;
  const std::size_t count = along_u ? s.u.control_count : s.v.control_count,
                    levels = along_u ? s.v.control_count : s.u.control_count,
                    dimension = s.controls.dimension;
  const auto at = [&](std::size_t i, std::size_t level) {
    if (apex_side == 1 || apex_side == 2) level = levels - 1 - level;
    const auto index = along_u ? i * levels + level : level * count + i;
    const auto* p = &s.controls.values[index * dimension];
    const double w = s.controls.rational ? p[3] : 1;
    return std::pair{Vector3{p[0] / w, p[1] / w, p[2] / w}, w};
  };
  const auto apex = at(0, 0).first;
  double before = 0;
  for (std::size_t level = 0; level < levels; ++level) {
    // The ratio of the longest generator holds for all of them.
    double longest = 0, ratio = 0;
    for (std::size_t i = 0; i < count; ++i) {
      const auto whole = Sub(at(i, levels - 1).first, apex);
      const double square = Dot(whole, whole);
      if (square > longest) {
        longest = square;
        ratio = Dot(Sub(at(i, level).first, apex), whole) / square;
      }
    }
    if (!(longest > 0) || (level && ratio <= before))
      return Return::Err(
          Failure("Spline patch apex has no advancing generators"));
    before = ratio;
    for (std::size_t i = 0; i < count; ++i) {
      const auto [point, weight] = at(i, level);
      const auto [last, last_weight] = at(i, levels - 1);
      if (Length(Sub(Sub(point, apex), Scale(Sub(last, apex), ratio))) >
              tolerance / 1024 ||
          std::abs(weight - last_weight) > 1e-12 * last_weight)
        return Return::Err(
            Failure("Spline patch apex requires straight generators"));
    }
  }
  auto out = r;
  const unsigned low = along_u ? 2 : 0;
  const double quarter = (r[low + 1] - r[low]) / 4;
  if (apex_side == 0 || apex_side == 3)
    out[low] += quarter;
  else
    out[low + 1] -= quarter;
  return Return::Ok(out);
}

// A side that collapses to a point without straight generators. The patch is
// split into strips, each half as long as the one before. Every two adjacent
// strips together are simple, and all others are separated by planes. The rest
// at the point lies within a quarter of the tolerance around it.
Result<bool> SimpleUpToApex(const NurbsSurfaceGeometry& s, unsigned apex_side,
                            const Rectangle& r, double tolerance,
                            uint64_t& checks) {
  using Return = Result<bool>;
  const unsigned low = apex_side % 2 == 0 ? 2 : 0;
  const bool at_low = apex_side == 0 || apex_side == 3;
  const double length = r[low + 1] - r[low];
  // The part between two distances from the collapsed side.
  const auto between = [&](double near, double far) {
    auto out = r;
    if (at_low) {
      out[low] = near > 0 ? r[low] + near : r[low];
      out[low + 1] = far < length ? r[low] + far : r[low + 1];
    } else {
      out[low] = far < length ? r[low + 1] - far : r[low];
      out[low + 1] = near > 0 ? r[low + 1] - near : r[low + 1];
    }
    return out;
  };
  const auto apex = Points(Side(s, apex_side), false).front();
  constexpr unsigned kMaxStrips = 48, kParts = 4;
  struct Strip {
    std::array<V, kParts> parts;
  };
  std::vector<Strip> strips;
  bool reached = false;
  for (unsigned k = 0; k < kMaxStrips && !reached; ++k) {
    const double far = std::ldexp(length, -static_cast<int>(k)), near = far / 2;
    Strip strip;
    const auto range = between(near, far);
    const unsigned across = low == 0 ? 2 : 0;
    for (unsigned i = 0; i < kParts; ++i) {
      auto part = range;
      part[across] =
          std::lerp(r[across], r[across + 1], static_cast<double>(i) / kParts);
      part[across + 1] = i + 1 == kParts
                             ? r[across + 1]
                             : std::lerp(r[across], r[across + 1],
                                         static_cast<double>(i + 1) / kParts);
      const auto bounds = EncloseNurbsSurface(s, part, apex, checks);
      if (!bounds.ok()) return Return::Err(bounds.error());
      strip.parts[i] = bounds.value().position;
    }
    const auto pair = between(near, std::min(2 * far, length));
    const auto piece = RestrictNurbsSurface(s, pair, checks);
    if (!piece.ok()) return Return::Err(piece.error());
    const auto simple = Injective(piece.value(), pair, checks);
    if (!simple.ok()) return simple;
    strips.push_back(strip);
    const auto rest = EncloseNurbsSurface(s, between(0, near), apex, checks);
    if (!rest.ok()) return Return::Err(rest.error());
    reached = b::Length(rest.value().position) <= tolerance / 4;
  }
  if (!reached)
    return Return::Err(Failure("Spline patch does not approach its apex"));
  const auto middle = [](const V& v) {
    return Vector3{static_cast<double>(std::midpoint(v[0].low, v[0].high)),
                   static_cast<double>(std::midpoint(v[1].low, v[1].high)),
                   static_cast<double>(std::midpoint(v[2].low, v[2].high))};
  };
  for (std::size_t i = 0; i < strips.size(); ++i)
    for (std::size_t k = i + 2; k < strips.size(); ++k)
      for (const auto& x : strips[i].parts)
        for (const auto& y : strips[k].parts) {
          if (!b::Spend(checks, 8)) return Return::Err(Limit());
          const auto a = middle(x), c = middle(y);
          bool separate = false;
          for (const Vector3 axis : {a, Sub(a, c), Vector3{1, 0, 0},
                                     Vector3{0, 1, 0}, Vector3{0, 0, 1}}) {
            const auto p = b::Dot(x, b::Vec(axis)), q = b::Dot(y, b::Vec(axis));
            separate = separate || p.high < q.low || q.high < p.low;
          }
          if (!separate)
            return Return::Err(
                Failure("Spline patch returns to the point of its apex"));
        }
  return Return::Ok(true);
}
// --- Volume ---------------------------------------------------------------
std::pair<Tensor, Tensor> Halves(const Tensor& a, bool along_u) {
  Tensor left = a, right = a;
  const unsigned n = along_u ? a.p : a.q, lines = along_u ? a.q : a.p;
  std::vector<I> line(n + 1);
  for (unsigned l = 0; l <= lines; ++l) {
    const auto at = [&](Tensor& t, unsigned i) -> I& {
      return along_u ? t.At(i, l) : t.At(l, i);
    };
    for (unsigned i = 0; i <= n; ++i)
      line[i] = along_u ? a.At(i, l) : a.At(l, i);
    for (unsigned level = 0; level <= n; ++level) {
      at(left, level) = line[0];
      at(right, n - level) = line[n - level];
      for (unsigned i = 0; i + level < n; ++i)
        line[i] = b::Mul(b::Add(line[i], line[i + 1]), b::Exact(.5));
    }
  }
  return {std::move(left), std::move(right)};
}
// The homogeneous coordinates Q of S - origin give the flux density
// det(Q, Q_u, Q_v) / w^3, because derivatives of w only add multiples of Q.
Result<I> Flux(const NurbsSurfaceGeometry& s, Vector3 origin,
               uint64_t& checks) {
  using Return = Result<I>;
  const unsigned p = s.u.degree, q = s.v.degree;
  I sum{};
  for (std::size_t i = 0; i + 1 < s.u.knots.size(); ++i) {
    const auto strip =
        RestrictAxis(s, true, s.u.knots[i], s.u.knots[i + 1], checks);
    if (!strip.ok()) return Return::Err(strip.error());
    for (std::size_t j = 0; j + 1 < s.v.knots.size(); ++j) {
      const auto patch = RestrictAxis(strip.value(), false, s.v.knots[j],
                                      s.v.knots[j + 1], checks);
      if (!patch.ok()) return Return::Err(patch.error());
      if (!b::Spend(checks, 1024)) return Return::Err(Limit());
      const auto [h, w] = Relative(patch.value(), origin);
      Tensor density(3 * p - 1, 3 * q - 1);
      for (unsigned m = 0; m < 3; ++m) {
        const auto &y = h[(m + 1) % 3], &z = h[(m + 2) % 3];
        auto normal = Product(DerivativeU(y), DerivativeV(z));
        Accumulate(normal, Product(DerivativeU(z), DerivativeV(y)), true);
        Accumulate(density, Product(h[m], normal), false);
      }
      struct Part {
        Tensor density, w;
        long double area;
        unsigned depth;
      };
      std::vector<Part> pending{{std::move(density), w, 1, 0}};
      while (!pending.empty()) {
        if (!b::Spend(checks, 64)) return Return::Err(Limit());
        auto part = std::move(pending.back());
        pending.pop_back();
        const auto range = Range(part.w);
        if (range.low <= 0)
          return Return::Err(Failure("Spline patch weights must be positive"));
        const auto low = range.low / range.high;
        if (low * low * low < .98L && part.depth < 12) {
          // Halve the direction in which the weights vary more.
          long double du = 0, dv = 0;
          for (unsigned k = 0; k <= p; ++k)
            for (unsigned l = 0; l <= q; ++l) {
              if (k)
                du = std::max(du, std::abs(part.w.At(k, l).low -
                                           part.w.At(k - 1, l).low));
              if (l)
                dv = std::max(dv, std::abs(part.w.At(k, l).low -
                                           part.w.At(k, l - 1).low));
            }
          auto [d0, d1] = Halves(part.density, du >= dv);
          auto [w0, w1] = Halves(part.w, du >= dv);
          pending.push_back(
              {std::move(d0), std::move(w0), part.area / 2, part.depth + 1});
          pending.push_back(
              {std::move(d1), std::move(w1), part.area / 2, part.depth + 1});
          continue;
        }
        // The integral of a Bernstein polynomial is its mean coefficient.
        I mean{};
        long double magnitude = 0;
        for (const auto x : part.density.c) {
          mean = b::Add(mean, x);
          magnitude += std::max(std::abs(x.low), std::abs(x.high));
        }
        const auto count =
            b::Exact(static_cast<long double>(part.density.c.size()));
        const auto cube = b::Mul(range, b::Mul(range, range));
        const auto inverse = b::Div(b::Exact(1), cube);
        const auto center = std::midpoint(inverse.low, inverse.high),
                   radius = (inverse.high - inverse.low) / 2 * (1 + 1e-12L);
        const auto error = magnitude * radius * (1 + 1e-12L);
        const auto integral =
            b::Mul(b::Div(b::Add(b::Mul(mean, b::Exact(center)),
                                 b::Enclose(-error, error)),
                          count),
                   b::Exact(part.area));
        if (!b::Valid(integral))
          return Return::Err(Failure("Spline patch volume is unrepresentable"));
        sum = b::Add(sum, integral);
      }
    }
  }
  return Return::Ok(sum);
}
}  // namespace

Result<NurbsSurfaceGeometry> RestrictNurbsSurface(
    const NurbsSurfaceGeometry& surface, const std::array<double, 4>& r,
    uint64_t& checks) {
  // Cutting the longer axis first leaves less work for the other one.
  const bool u_first = surface.u.control_count >= surface.v.control_count;
  const auto cut = [&](const NurbsSurfaceGeometry& s, bool along_u) {
    return RestrictAxis(s, along_u, r[along_u ? 0 : 2], r[along_u ? 1 : 3],
                        checks);
  };
  const auto strip = cut(surface, u_first);
  return strip.ok() ? cut(strip.value(), !u_first) : strip;
}
Result<SurfaceBounds> EncloseNurbsSurface(const NurbsSurfaceGeometry& surface,
                                          const std::array<double, 4>& r,
                                          Vector3 origin, uint64_t& checks) {
  using Return = Result<SurfaceBounds>;
  const auto part = RestrictNurbsSurface(surface, r, checks);
  if (!part.ok()) return Return::Err(part.error());
  const auto jet = Enclose(part.value(), origin, checks);
  if (!jet.ok()) return Return::Err(jet.error());
  return Return::Ok({jet.value().p, jet.value().u, jet.value().v});
}
Result<bool> CertifyRegularNurbsSurface(const NurbsSurfaceGeometry& surface,
                                        const std::array<double, 4>& r,
                                        double tolerance, uint64_t& checks,
                                        bool closed_u) {
  const auto part = RestrictNurbsSurface(surface, r, checks);
  if (!part.ok()) return Result<bool>::Err(part.error());
  if (closed_u) return Injective(part.value(), r, checks, true);
  if (const auto side = CollapsedSide(part.value(), tolerance))
    return SimpleUpToApex(part.value(), *side, r, tolerance, checks);
  return Injective(part.value(), r, checks);
}
std::optional<unsigned> CollapsedSide(const NurbsSurfaceGeometry& surface,
                                      double tolerance) {
  for (unsigned side = 0; side < 4; ++side) {
    const auto points = Points(Side(surface, side), false);
    if (std::all_of(points.begin(), points.end(), [&](const auto& p) {
          return Length(Sub(p, points.front())) <= tolerance / 1024;
        }))
      return side;
  }
  return std::nullopt;
}
Result<NurbsSurfaceGeometry> PrepareNurbsSurface(
    const NurbsSurfaceGeometry& source, double tolerance) {
  using Return = Result<NurbsSurfaceGeometry>;
  if (!std::isfinite(tolerance) || tolerance <= 0)
    return Return::Err(
        Failure("Spline surface needs a finite positive tolerance"));
  const auto clamped = [](const SplineAxis& axis) {
    return !axis.knots.empty() &&
           axis.knots.size() == axis.multiplicities.size() &&
           axis.multiplicities.front() == axis.degree + 1 &&
           axis.multiplicities.back() == axis.degree + 1;
  };
  constexpr unsigned kMaxDegree = 7;
  if (!clamped(source.u) || !clamped(source.v) || !source.u.degree ||
      !source.v.degree || source.u.degree > kMaxDegree ||
      source.v.degree > kMaxDegree ||
      source.controls.dimension != (source.controls.rational ? 4 : 3))
    return Return::Err(
        Failure("Spline patches require clamped 3D surfaces up to degree 7"));
  const Rectangle domain{source.u.knots.front(), source.u.knots.back(),
                         source.v.knots.front(), source.v.knots.back()};
  // Validates sizes, knots, weights and scalars before any direct access.
  const auto valid =
      EvaluateSurface(GeometryPayload{source}, domain[0], domain[2]);
  if (!valid.ok()) return Return::Err(valid.error());
  return Return::Ok(WithoutStops(WithoutStops(source, true, tolerance / 1024),
                                 false, tolerance / 1024));
}
Result<NurbsPatch> ValidateNurbsPatch(std::span<const PlanarCurve> curves,
                                      const NurbsSurfaceGeometry& source,
                                      bool natural_sense, Vector3 volume_origin,
                                      double tolerance, uint64_t& checks) {
  using Return = Result<NurbsPatch>;
  if (!std::isfinite(tolerance) || tolerance <= 0)
    return Return::Err(
        Failure("Spline patch needs a finite positive tolerance"));
  if (curves.size() != 4 && curves.size() != 3)
    return Return::Err(
        Failure("Spline patches require four edges along parameter lines, or "
                "three and a side that is a point"));
  const auto prepared = PrepareNurbsSurface(source, tolerance);
  if (!prepared.ok()) return Return::Err(prepared.error());
  const auto& surface = prepared.value();
  const Rectangle domain{source.u.knots.front(), source.u.knots.back(),
                         source.v.knots.front(), source.v.knots.back()};
  std::array<std::array<double, 2>, 4> middle{};
  std::array<Vector3, 4> corner{};
  std::array<PlanarCurve, 4> edges{};
  std::optional<unsigned> apex_side, apex_edge;
  if (curves.size() == 4) {
    std::copy(curves.begin(), curves.end(), edges.begin());
  } else {
    apex_side = CollapsedSide(surface, tolerance);
    if (!apex_side)
      return Return::Err(
          Failure("Spline patches with three edges need a side that is a "
                  "point"));
    const auto apex = Points(Side(surface, *apex_side), false).front();
    for (unsigned i = 0; i < 3 && !apex_edge; ++i) {
      if (!curves[i].geometry)
        return Return::Err(Failure("Spline patch edge interval is invalid"));
      const auto start = EvaluateCurve(*curves[i].geometry, curves[i].start);
      if (!start.ok()) return Return::Err(start.error());
      if (Length(Sub(start.value().position, apex)) <= tolerance) apex_edge = i;
    }
    if (!apex_edge)
      return Return::Err(Failure("Spline patch edges do not reach its apex"));
    // The collapsed side precedes the edge that starts at the apex.
    for (unsigned i = 0, k = 0; i < 4; ++i)
      if (i != *apex_edge) edges[i] = curves[k++];
    corner[*apex_edge] = apex;
  }
  for (unsigned i = 0; i < 4; ++i) {
    if (apex_edge && i == *apex_edge) continue;
    const auto& c = edges[i];
    if (!c.geometry || !std::isfinite(c.start) || !std::isfinite(c.end) ||
        c.start == c.end)
      return Return::Err(Failure("Spline patch edge interval is invalid"));
    const auto start = EvaluateCurve(*c.geometry, c.start),
               center =
                   EvaluateCurve(*c.geometry, std::midpoint(c.start, c.end));
    if (!start.ok()) return Return::Err(start.error());
    if (!center.ok()) return Return::Err(center.error());
    corner[i] = start.value().position;
    if (!b::Spend(checks, 1024)) return Return::Err(Limit());
    const GeometryPayload payload{surface};
    auto uv = InvertSurface(payload, center.value().position, tolerance / 1024);
    if (!uv.ok())
      uv = InvertSurface(payload, center.value().position, tolerance);
    if (!uv.ok()) return Return::Err(uv.error());
    middle[i] = {uv.value().u, uv.value().v};
    // Parameter lines of a file usually lie on knots.
    for (unsigned k = 0; k < 2; ++k) {
      const auto& axis = k ? surface.v : surface.u;
      for (const double knot : axis.knots)
        if (std::abs(middle[i][k] - knot) <
            1e-6 * (axis.knots.back() - axis.knots.front()))
          middle[i][k] = knot;
    }
  }
  if (apex_edge) {
    // The middle of the collapsed side is opposite to that of the third edge.
    const unsigned fixed = *apex_side % 2 == 0 ? 1 : 0;
    middle[*apex_edge] = middle[(*apex_edge + 2) % 4];
    middle[*apex_edge][fixed] =
        domain[2 * fixed + (*apex_side == 1 || *apex_side == 2 ? 1 : 0)];
  }
  // On closed surfaces, both ends of the domain are the same line. The middle
  // of the neighboring edge tells the side of the seam.
  const auto beside = [&](double at, double inside, unsigned axis, bool lower) {
    if (lower ? at < inside : at > inside) return at;
    const double low = domain[2 * axis], high = domain[2 * axis + 1];
    return at == low ? high : at == high ? low : at;
  };
  const std::array<unsigned, 4> forward{0, 1, 2, 3}, backward{0, 3, 2, 1};
  std::optional<ParseError> first_error;
  for (unsigned rotation = 0; rotation < 4; ++rotation) {
    // Loop position of each side; the sides run counterclockwise in UV.
    std::array<unsigned, 4> at{};
    for (unsigned i = 0; i < 4; ++i)
      at[(natural_sense ? forward : backward)[i]] = (i + rotation) % 4;
    if (apex_edge && at[*apex_side] != *apex_edge) continue;
    const double inside_u = middle[at[0]][0], inside_v = middle[at[1]][1];
    const Rectangle r{beside(middle[at[3]][0], inside_u, 0, true),
                      beside(middle[at[1]][0], inside_u, 0, false),
                      beside(middle[at[0]][1], inside_v, 1, true),
                      beside(middle[at[2]][1], inside_v, 1, false)};
    if (!(r[0] < r[1]) || !(r[2] < r[3])) continue;
    // Corners: (u0,v0), (u1,v0), (u1,v1), (u0,v1).
    bool corners = true;
    for (unsigned side = 0; side < 4 && corners; ++side) {
      const auto p = EvaluateSurface(GeometryPayload{surface},
                                     side == 1 || side == 2 ? r[1] : r[0],
                                     side >= 2 ? r[3] : r[2]);
      if (!p.ok()) return Return::Err(p.error());
      const auto& edge =
          natural_sense ? corner[at[side]] : corner[(at[side] + 1) % 4];
      corners = Length(Sub(p.value().position, edge)) <= tolerance;
    }
    if (!corners) continue;
    auto patch = Restrict(surface, r, checks);
    if (!patch.ok()) return Return::Err(patch.error());
    std::optional<ParseError> error;
    for (unsigned side = 0; side < 4 && !error; ++side) {
      if (apex_side && side == *apex_side) continue;
      const auto follows =
          FollowsSide(edges[at[side]], Side(patch.value(), side),
                      (side >= 2) == natural_sense, tolerance, checks);
      if (!follows.ok()) error = follows.error();
    }
    if (error) {
      if (error->code == ErrorCode::kResourceLimit) return Return::Err(*error);
      if (!first_error) first_error = error;
      continue;
    }
    auto simple = Result<Rectangle>::Ok(r);
    if (apex_side)
      simple = WithoutApex(patch.value(), *apex_side, r, tolerance);
    auto injective = Result<bool>::Ok(true);
    if (!simple.ok()) {
      injective =
          SimpleUpToApex(patch.value(), *apex_side, r, tolerance, checks);
    } else {
      auto regular = Result<NurbsSurfaceGeometry>::Ok(patch.value());
      if (apex_side) regular = Restrict(patch.value(), simple.value(), checks);
      if (!regular.ok()) return Return::Err(regular.error());
      injective = Injective(regular.value(), simple.value(), checks);
    }
    if (!injective.ok()) return Return::Err(injective.error());
    const auto flux = Flux(patch.value(), volume_origin, checks);
    if (!flux.ok()) return Return::Err(flux.error());
    return Return::Ok(
        {std::move(patch).value(), b::Mul(flux.value(), b::Exact(2))});
  }
  return Return::Err(first_error ? *first_error
                                 : Failure("Spline patch edges do not bound a "
                                           "parameter rectangle in the "
                                           "direction of the face"));
}
NurbsCurveGeometry WithoutStops(NurbsCurveGeometry curve, double allowance) {
  if (curve.controls.dimension != 3) return curve;
  // A curve is a surface with one line.
  NurbsSurfaceGeometry strip;
  strip.u = std::move(curve.axis);
  strip.v.control_count = 1;
  strip.controls = std::move(curve.controls);
  strip = WithoutStops(std::move(strip), true, allowance);
  curve.axis = std::move(strip.u);
  curve.controls = std::move(strip.controls);
  return curve;
}
Result<NurbsCurveGeometry> ParameterLine(const NurbsSurfaceGeometry& surface,
                                         bool along_u, double at,
                                         uint64_t& checks) {
  using Return = Result<NurbsCurveGeometry>;
  const auto invalid = [](const SplineAxis& axis) {
    return !axis.degree || axis.degree >= axis.control_count ||
           axis.knots.size() < 2 ||
           axis.knots.size() != axis.multiplicities.size() ||
           axis.multiplicities.front() != axis.degree + 1 ||
           axis.multiplicities.back() != axis.degree + 1;
  };
  const std::size_t dimension = surface.controls.dimension;
  if (invalid(surface.u) || invalid(surface.v) ||
      dimension != (surface.controls.rational ? 4u : 3u) ||
      surface.controls.values.size() !=
          dimension * surface.u.control_count * surface.v.control_count)
    return Return::Err(Failure("Parameter lines require a clamped B-surface"));
  const auto& across = along_u ? surface.v : surface.u;
  const double low = across.knots.front(), high = across.knots.back();
  if (!(at >= low) || !(at <= high))
    return Return::Err(Failure("Parameter line is outside its B-surface"));
  // The line is a side of the larger part of the surface next to it.
  const bool upper = at - low < high - at;
  const auto part = RestrictAxis(surface, !along_u, upper ? at : low,
                                 upper ? high : at, checks);
  if (!part.ok()) return Return::Err(part.error());
  auto line = Side(part.value(), along_u ? (upper ? 0 : 2) : (upper ? 3 : 1));
  line.axis.periodic = line.axis.closed = false;
  return Return::Ok(std::move(line));
}
Result<bool> FollowsCurve(const PlanarCurve& edge,
                          const NurbsCurveGeometry& curve, bool reverse,
                          double tolerance, uint64_t& checks) {
  return FollowsSide(edge, curve, reverse, tolerance, checks);
}
Id WriteNurbsSurface(StepWriter& writer, const NurbsSurfaceGeometry& surface) {
  const std::size_t columns = surface.v.control_count,
                    dimension = surface.controls.dimension;
  std::string rows = "(", weights = "(";
  for (std::size_t i = 0; i < surface.u.control_count; ++i) {
    if (i) {
      rows += ',';
      weights += ',';
    }
    std::vector<Id> points;
    weights += '(';
    for (std::size_t j = 0; j < columns; ++j) {
      const auto* p = &surface.controls.values[(i * columns + j) * dimension];
      const long double w = surface.controls.rational ? p[3] : 1;
      points.push_back(writer.Point({static_cast<double>(p[0] / w),
                                     static_cast<double>(p[1] / w),
                                     static_cast<double>(p[2] / w)}));
      if (j) weights += ',';
      weights += writer.Number(static_cast<double>(w));
    }
    weights += ')';
    rows += References(points);
  }
  rows += ')';
  weights += ')';
  const auto list = [&](const SplineAxis& axis) {
    std::pair<std::string, std::string> out{"(", "("};
    for (std::size_t i = 0; i < axis.knots.size(); ++i) {
      if (i) {
        out.first += ',';
        out.second += ',';
      }
      out.first += std::to_string(axis.multiplicities[i]);
      out.second += writer.Number(axis.knots[i]);
    }
    out.first += ')';
    out.second += ')';
    return out;
  };
  const auto u = list(surface.u), v = list(surface.v);
  const auto degrees = std::to_string(surface.u.degree) + ',' +
                       std::to_string(surface.v.degree) + ',' + rows +
                       ",.UNSPECIFIED.,.F.,.F.,.F.";
  const auto knots = u.first + ',' + v.first + ',' + u.second + ',' + v.second +
                     ",.UNSPECIFIED.";
  if (!surface.controls.rational)
    return writer.Add("B_SPLINE_SURFACE_WITH_KNOTS(''," + degrees + ',' +
                      knots + ')');
  return writer.Add("(BOUNDED_SURFACE() B_SPLINE_SURFACE(" + degrees +
                    ") B_SPLINE_SURFACE_WITH_KNOTS(" + knots +
                    ") GEOMETRIC_REPRESENTATION_ITEM() "
                    "RATIONAL_B_SPLINE_SURFACE(" +
                    weights + ") REPRESENTATION_ITEM('') SURFACE())");
}
}  // namespace openswstep::internal
