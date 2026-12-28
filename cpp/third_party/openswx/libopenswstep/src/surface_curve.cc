// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "surface_curve.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "nurbs_wire.h"
#include "openparasolid/evaluate.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
using I = b::Interval;
// Bernstein coefficients of one coordinate over a parameter interval.
using Cubic = std::array<I, 4>;
ParseError Failure(const char* message) {
  return {ErrorCode::kUnsupportedFormat, 0, message};
}
ParseError Limit() {
  return {ErrorCode::kResourceLimit, 0,
          "Surface curve certificate work budget exhausted"};
}
double Dot(Vector3 a, Vector3 c) { return a.x * c.x + a.y * c.y + a.z * c.z; }
I Range(const Cubic& c) {
  I out = c[0];
  for (unsigned i = 1; i < 4; ++i)
    out = {std::min(out.low, c[i].low), std::max(out.high, c[i].high)};
  return out;
}
std::array<Cubic, 2> Halves(Cubic c) {
  std::array<Cubic, 2> out;
  for (unsigned level = 0; level < 4; ++level) {
    out[0][level] = c[0];
    out[1][3 - level] = c[3 - level];
    for (unsigned i = 0; i + level < 3; ++i)
      c[i] = b::Mul(b::Add(c[i], c[i + 1]), b::Exact(.5));
  }
  return out;
}
struct Sample {
  double u, v, du, dv;
  bool collapsed;  // at a side of the surface that is a point
};
// Moves the parameters of a point beside the surface to its foot point, which
// can lie on a side of the surface.
SurfaceParameters Settle(const NurbsSurfaceGeometry &surface, Vector3 point,
                         SurfaceParameters found) {
  const GeometryPayload payload{surface};
  const std::array<double, 4> domain{
      surface.u.knots.front(), surface.u.knots.back(), surface.v.knots.front(),
      surface.v.knots.back()};
  constexpr unsigned kSteps = 20;
  for (unsigned step = 0; step < kSteps; ++step) {
    const auto s = EvaluateSurface(payload, found.u, found.v);
    if (!s.ok())
      break;
    const auto &p = s.value().position, &a = s.value().u_derivative,
               &c = s.value().v_derivative;
    const Vector3 d{point.x - p.x, point.y - p.y, point.z - p.z};
    const double aa = Dot(a, a), ac = Dot(a, c), cc = Dot(c, c), ad = Dot(a, d),
                 cd = Dot(c, d), determinant = aa * cc - ac * ac;
    if (!(determinant > 1e-12 * aa * cc))
      break;
    double u = found.u + (ad * cc - cd * ac) / determinant,
           v = found.v + (cd * aa - ad * ac) / determinant;
    // On a side, only the parameter along it remains.
    if (u < domain[0] || u > domain[1]) {
      u = std::clamp(u, domain[0], domain[1]);
      v = found.v + (cd - (u - found.u) * ac) / cc;
    } else if (v < domain[2] || v > domain[3]) {
      v = std::clamp(v, domain[2], domain[3]);
      u = found.u + (ad - (v - found.v) * ac) / aa;
    }
    u = std::clamp(u, domain[0], domain[1]);
    v = std::clamp(v, domain[2], domain[3]);
    const auto next = EvaluateSurface(payload, u, v);
    if (!next.ok())
      break;
    const auto &q = next.value().position;
    const double rest = std::hypot(point.x - q.x, point.y - q.y, point.z - q.z);
    if (!(rest < found.residual))
      break;
    found = {u, v, rest};
  }
  return found;
}
// Point and direction in the parameter space for a point of the curve.
Result<Sample> Locate(const NurbsSurfaceGeometry& surface,
                      const CurveEvaluation& at, double tolerance,
                      std::optional<Sample> seed) {
  using Return = Result<Sample>;
  const GeometryPayload payload{surface};
  const auto invert = [&](double limit) {
    return seed ? InvertSurface(payload, at.position, limit,
                                SurfaceParameterSeed{seed->u, seed->v})
                : InvertSurface(payload, at.position, limit);
  };
  // A coarse limit may stop far from the foot point. Points beside the surface
  // need it, however. The certificate decides in both cases.
  auto uv = invert(tolerance / 1024);
  if (!uv.ok()) {
    uv = invert(tolerance);
    if (uv.ok())
      uv = Result<SurfaceParameters>::Ok(
          Settle(surface, at.position, uv.value()));
  }
  if (!uv.ok()) return Return::Err(uv.error());
  const auto s = EvaluateSurface(payload, uv.value().u, uv.value().v);
  if (!s.ok()) return Return::Err(s.error());
  const auto &a = s.value().u_derivative, &c = s.value().v_derivative,
             &d = at.first_derivative;
  const double aa = Dot(a, a), ac = Dot(a, c), cc = Dot(c, c),
               determinant = aa * cc - ac * ac;
  // Where a side of the surface is a point, one parameter means nothing.
  const double size_u = std::sqrt(aa) *
                        (surface.u.knots.back() - surface.u.knots.front()),
               size_v = std::sqrt(cc) *
                        (surface.v.knots.back() - surface.v.knots.front());
  if (size_v <= tolerance / 1024 && size_u > tolerance)
    return Return::Ok(
        {uv.value().u, seed ? seed->v : uv.value().v, Dot(a, d) / aa, 0, true});
  if (size_u <= tolerance / 1024 && size_v > tolerance)
    return Return::Ok(
        {seed ? seed->u : uv.value().u, uv.value().v, 0, Dot(c, d) / cc, true});
  if (!(determinant > 1e-12 * aa * cc))
    return Return::Err(Failure("Surface curve passes a singular point"));
  return Return::Ok({uv.value().u, uv.value().v,
                     (Dot(a, d) * cc - Dot(c, d) * ac) / determinant,
                     (Dot(c, d) * aa - Dot(a, d) * ac) / determinant, false});
}
// The homogeneous coordinates of one span of a curve in space.
using Space = std::array<Cubic, 4>;
std::array<Space, 2> Halves(const Space& c) {
  std::array<Space, 2> out;
  for (unsigned k = 0; k < 4; ++k) {
    const auto halves = Halves(c[k]);
    out[0][k] = halves[0];
    out[1][k] = halves[1];
  }
  return out;
}
// One part of both curves over the same parameter interval.
struct Part {
  Space curve;
  std::array<Cubic, 2> uv;
  unsigned depth;
};
double Middle(I x) { return static_cast<double>(std::midpoint(x.low, x.high)); }
std::array<double, 4> Domain(const NurbsSurfaceGeometry& s) {
  return {s.u.knots.front(), s.u.knots.back(), s.v.knots.front(),
          s.v.knots.back()};
}
// --- Composition ----------------------------------------------------------
// Bernstein coefficients of a polynomial of any degree.
using Polynomial = std::vector<I>;
long double Choose(std::size_t n, std::size_t k) {
  long double out = 1;
  for (std::size_t i = 1; i <= k; ++i)
    out =
        out * static_cast<long double>(n + 1 - i) / static_cast<long double>(i);
  return std::round(out);
}
Polynomial Product(const Polynomial& a, const Polynomial& c) {
  const auto p = a.size() - 1, q = c.size() - 1;
  Polynomial out(p + q + 1);
  // Binomials of these degrees are exact in long double.
  for (std::size_t i = 0; i <= p; ++i)
    for (std::size_t j = 0; j <= q; ++j)
      out[i + j] = b::Add(
          out[i + j],
          b::Mul(b::Exact(Choose(p, i) * Choose(q, j)), b::Mul(a[i], c[j])));
  for (std::size_t i = 0; i <= p + q; ++i)
    out[i] = b::Div(out[i], b::Exact(Choose(p + q, i)));
  return out;
}
Polynomial Sum(const Polynomial& a, const Polynomial& c) {
  Polynomial out(a.size());
  for (std::size_t i = 0; i < a.size(); ++i) out[i] = b::Add(a[i], c[i]);
  return out;
}
// The de Casteljau algorithm with polynomials instead of numbers: the value of
// a Bezier curve with the controls `p` at the parameter x, where y = 1 - x.
Polynomial Insert(std::vector<Polynomial> p, const Polynomial& x,
                  const Polynomial& y) {
  for (std::size_t level = p.size(); level > 1; --level)
    for (std::size_t i = 0; i + 1 < level; ++i)
      p[i] = Sum(Product(y, p[i]), Product(x, p[i + 1]));
  return p.front();
}
// The Bezier patches between the knots, extracted when needed.
class Patches {
 public:
  explicit Patches(const NurbsSurfaceGeometry& surface) : surface_(surface) {}
  Result<const NurbsSurfaceGeometry*> At(std::size_t i, std::size_t j,
                                         uint64_t& checks) {
    using Return = Result<const NurbsSurfaceGeometry*>;
    const std::pair key{i, j};
    auto found = patches_.find(key);
    if (found == patches_.end()) {
      const auto &u = surface_.u.knots, &v = surface_.v.knots;
      auto patch = RestrictNurbsSurface(
          surface_, {u[i], u[i + 1], v[j], v[j + 1]}, checks);
      if (!patch.ok()) return Return::Err(patch.error());
      found = patches_.emplace(key, std::move(patch).value()).first;
    }
    return Return::Ok(&found->second);
  }

 private:
  const NurbsSurfaceGeometry& surface_;
  std::map<std::pair<std::size_t, std::size_t>, NurbsSurfaceGeometry> patches_;
};
// Bounds the distance between a part and the image of its parameter curve under
// the polynomials of one patch, also where the curve is beyond that patch.
long double Bound(const NurbsSurfaceGeometry& patch, const Part& part) {
  const auto local = [](const Cubic& c, const SplineAxis& axis) {
    const auto low = b::Exact(axis.knots.front()),
               size = b::Sub(b::Exact(axis.knots.back()), low);
    std::array<Polynomial, 2> out;  // x and 1 - x
    for (const auto value : c) {
      out[0].push_back(b::Div(b::Sub(value, low), size));
      out[1].push_back(b::Sub(b::Exact(1), out[0].back()));
    }
    return out;
  };
  const auto x = local(part.uv[0], patch.u), y = local(part.uv[1], patch.v);
  const std::size_t p = patch.u.degree, q = patch.v.degree,
                    dimension = patch.controls.dimension;
  // Coordinates relative to the start of the part lose less precision.
  std::array<I, 3> origin{};
  for (unsigned k = 0; k < 3; ++k)
    origin[k] = b::Exact(Middle(b::Div(part.curve[k][0], part.curve[3][0])));
  std::array<Polynomial, 4> image;
  for (unsigned k = 0; k < 4; ++k) {
    if (k == 3 && !patch.controls.rational) {
      image[3].assign(3 * (p + q) + 1, b::Exact(1));
      continue;
    }
    std::vector<Polynomial> rows;
    for (std::size_t i = 0; i <= p; ++i) {
      std::vector<Polynomial> row;
      for (std::size_t j = 0; j <= q; ++j) {
        const auto* at = &patch.controls.values[(i * (q + 1) + j) * dimension];
        const auto w = b::Exact(patch.controls.rational ? at[3] : 1);
        row.push_back(
            {k == 3 ? w : b::Sub(b::Exact(at[k]), b::Mul(origin[k], w))});
      }
      rows.push_back(Insert(std::move(row), y[0], y[1]));
    }
    image[k] = Insert(std::move(rows), x[0], x[1]);
  }
  // The distance is the largest coefficient of S W - C w over w W, with the
  // weights w of the surface and W of the curve.
  const Polynomial curve_weight(part.curve[3].begin(), part.curve[3].end());
  long double weight = b::kInfinity, other = b::kInfinity;
  for (const auto w : image[3]) weight = std::min(weight, w.low);
  for (const auto w : curve_weight) other = std::min(other, w.low);
  if (!(weight > 0) || !(other > 0)) return b::kInfinity;
  b::Vector gap{};
  for (unsigned k = 0; k < 3; ++k) {
    Polynomial curve;
    for (unsigned i = 0; i < 4; ++i)
      curve.push_back(
          b::Sub(part.curve[k][i], b::Mul(origin[k], part.curve[3][i])));
    const auto target = Product(curve, image[3]),
               raised = Product(image[k], curve_weight);
    gap[k] = {b::kInfinity, -b::kInfinity};
    for (std::size_t i = 0; i < target.size(); ++i) {
      const auto d = b::Sub(raised[i], target[i]);
      if (!b::Valid(d)) return b::kInfinity;
      gap[k] = {std::min(gap[k].low, d.low), std::max(gap[k].high, d.high)};
    }
  }
  return b::Div(b::Exact(b::Length(gap)),
                b::Enclose(weight * other, weight * other))
      .high;
}
// Every point of the parameter curve lies on one of the patches that its box
// touches. Returns false if the bound does not hold even for short parts.
Result<bool> Certified(const NurbsSurfaceGeometry& surface, Patches& patches,
                       const Part& whole, double allowance, uint64_t& checks) {
  using Return = Result<bool>;
  // First and last knot span of an axis that a range touches.
  const auto spans = [](const SplineAxis& axis, I range) {
    std::array<std::size_t, 2> out{0, axis.knots.size() - 2};
    while (out[0] < out[1] && axis.knots[out[0] + 1] < range.low) ++out[0];
    while (out[1] > out[0] && axis.knots[out[1]] > range.high) --out[1];
    return out;
  };
  const GeometryPayload payload{surface};
  const auto domain = Domain(surface);
  std::vector<Part> pending{whole};
  while (!pending.empty()) {
    const auto part = pending.back();
    pending.pop_back();
    const auto u = spans(surface.u, Range(part.uv[0])),
               v = spans(surface.v, Range(part.uv[1]));
    constexpr std::size_t kMaxPatches = 16;
    bool close = (u[1] - u[0] + 1) * (v[1] - v[0] + 1) <= kMaxPatches;
    for (auto i = u[0]; i <= u[1] && close; ++i)
      for (auto j = v[0]; j <= v[1] && close; ++j) {
        if (!b::Spend(checks, 4096)) return Return::Err(Limit());
        const auto patch = patches.At(i, j, checks);
        if (!patch.ok()) return Return::Err(patch.error());
        close = Bound(*patch.value(), part) <= allowance;
      }
    if (close) continue;
    const auto curve = Halves(part.curve);
    const auto hu = Halves(part.uv[0]), hv = Halves(part.uv[1]);
    const auto middle = EvaluateSurface(
        payload, std::clamp(Middle(hu[1][0]), domain[0], domain[1]),
        std::clamp(Middle(hv[1][0]), domain[2], domain[3]));
    if (!middle.ok()) return Return::Err(middle.error());
    const auto& p = middle.value().position;
    const auto at = [&](unsigned k) {
      return Middle(b::Div(curve[1][k][0], curve[1][3][0]));
    };
    const double gap = std::hypot(p.x - at(0), p.y - at(1), p.z - at(2));
    constexpr unsigned kMaxDepth = 14;
    if (gap > allowance || part.depth >= kMaxDepth) return Return::Ok(false);
    for (const unsigned half : {0u, 1u})
      pending.push_back({curve[half], {hu[half], hv[half]}, part.depth + 1});
  }
  return Return::Ok(true);
}
}  // namespace

Result<NurbsCurveGeometry> FitSurfaceCurve(const NurbsSurfaceGeometry& surface,
                                           const NurbsCurveGeometry& curve,
                                           double allowance, uint64_t& checks,
                                           bool seam) {
  using Return = Result<NurbsCurveGeometry>;
  const auto& axis = curve.axis;
  if (!std::isfinite(allowance) || allowance <= 0 || axis.degree < 1 ||
      axis.degree > 3 ||
      curve.controls.dimension != (curve.controls.rational ? 4 : 3) ||
      axis.periodic || surface.u.periodic || surface.v.periodic ||
      surface.u.knots.size() < 2 || surface.v.knots.size() < 2)
    return Return::Err(
        Failure("Surface curves require a spline up to degree three on an open "
                "B-surface"));
  NurbsCurveGeometry out;
  out.axis.degree = 3;
  out.controls.dimension = 2;
  auto& values = out.controls.values;
  const auto domain = Domain(surface);
  Patches patches(surface);
  const auto evaluate = [&](double t) {
    return EvaluateCurve(GeometryPayload{curve}, t);
  };
  // A point on the seam belongs to both sides; stay on the nearer one.
  const auto on_side = [&](const Result<Sample>& found, const Sample& near) {
    const double turn = domain[1] - domain[0], jump = found.value().u - near.u;
    if (!seam || std::abs(jump) <= turn / 2) return found;
    auto moved = found.value();
    moved.u =
        std::clamp(moved.u - std::copysign(turn, jump), domain[0], domain[1]);
    return Result<Sample>::Ok(moved);
  };
  const auto start = evaluate(axis.knots.front());
  if (!start.ok()) return Return::Err(start.error());
  auto left = Locate(surface, start.value(), allowance, std::nullopt);
  if (!left.ok()) return Return::Err(left.error());
  if (left.value().collapsed || seam) {
    // The curve just behind the point tells the other parameter or the side.
    const auto next =
        evaluate(std::lerp(axis.knots.front(), axis.knots[1], 1. / 1024));
    if (!next.ok()) return Return::Err(next.error());
    const auto inside = Locate(surface, next.value(), allowance, std::nullopt);
    if (!inside.ok()) return Return::Err(inside.error());
    left = Locate(surface, start.value(), allowance, inside.value());
    if (!left.ok()) return Return::Err(left.error());
    left = on_side(left, inside.value());
  }
  values = {left.value().u, left.value().v};
  out.axis.knots = {axis.knots.front()};
  out.axis.multiplicities = {4};
  for (std::size_t i = 0; i + 1 < axis.knots.size(); ++i) {
    const auto span =
        RestrictNurbsWire(curve, axis.knots[i], axis.knots[i + 1], checks);
    if (!span.ok()) return Return::Err(span.error());
    const auto& net = span.value().controls;
    if (net.values.size() != std::size_t{axis.degree + 1} * net.dimension)
      return Return::Err(Failure("Surface curve span is not a single piece"));
    struct Piece {
      Space curve;
      double low, high;
      unsigned depth;
    };
    Piece first{{}, axis.knots[i], axis.knots[i + 1], 0};
    for (unsigned k = 0; k < 4; ++k) {
      Cubic c{};
      for (unsigned j = 0; j <= axis.degree; ++j)
        c[j] =
            b::Exact(k < net.dimension ? net.values[j * net.dimension + k] : 1);
      // Raises the degree of the homogeneous coordinates to three.
      for (unsigned d = axis.degree; d < 3; ++d) {
        auto raised = c;
        for (unsigned j = 1; j <= d; ++j)
          raised[j] = b::Div(b::Add(b::Mul(b::Exact(j), c[j - 1]),
                                    b::Mul(b::Exact(d + 1 - j), c[j])),
                             b::Exact(d + 1));
        raised[d + 1] = c[d];
        c = raised;
      }
      first.curve[k] = c;
    }
    std::vector<Piece> pending{first};
    while (!pending.empty()) {
      const auto piece = pending.back();
      pending.pop_back();
      if (!b::Spend(checks, 256)) return Return::Err(Limit());
      const auto at = evaluate(piece.high);
      if (!at.ok()) return Return::Err(at.error());
      auto right = Locate(surface, at.value(), allowance, left.value());
      if (!right.ok()) return Return::Err(right.error());
      right = on_side(right, left.value());
      const double h = (piece.high - piece.low) / 3;
      const auto &l = left.value(), &r = right.value();
      std::array<std::array<double, 4>, 2> q{
          {{l.u, l.u + h * l.du, r.u - h * r.du, r.u},
           {l.v, l.v + h * l.dv, r.v - h * r.dv, r.v}}};
      Part part{piece.curve, {}, 0};
      // Edges along a side of the surface may leave it by rounding errors. The
      // certificate judges the moved controls.
      for (unsigned j = 0; j < 4; ++j) {
        q[0][j] = std::clamp(q[0][j], domain[0], domain[1]);
        q[1][j] = std::clamp(q[1][j], domain[2], domain[3]);
      }
      for (unsigned k = 0; k < 2; ++k)
        for (unsigned j = 0; j < 4; ++j) part.uv[k][j] = b::Exact(q[k][j]);
      const auto certified =
          Certified(surface, patches, part, allowance, checks);
      if (!certified.ok()) return Return::Err(certified.error());
      if (certified.value()) {
        for (unsigned j = 1; j < 4; ++j)
          values.insert(values.end(), {q[0][j], q[1][j]});
        out.axis.knots.push_back(piece.high);
        out.axis.multiplicities.push_back(3);
        left = right;
        continue;
      }
      const double mid = std::midpoint(piece.low, piece.high);
      constexpr unsigned kMaxDepth = 12;
      if (piece.depth >= kMaxDepth || mid == piece.low || mid == piece.high)
        return Return::Err(
            Failure("Edge does not follow its B-surface within the tolerance"));
      const auto halves = Halves(piece.curve);
      const Piece near{halves[0], piece.low, mid, piece.depth + 1},
          far{halves[1], mid, piece.high, piece.depth + 1};
      pending.push_back(far);
      pending.push_back(near);
    }
  }
  out.axis.multiplicities.back() = 4;
  out.axis.control_count = static_cast<uint32_t>(values.size() / 2);
  return Return::Ok(std::move(out));
}
}  // namespace openswstep::internal
