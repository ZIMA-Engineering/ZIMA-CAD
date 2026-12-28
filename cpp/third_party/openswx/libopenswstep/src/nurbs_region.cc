// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "nurbs_region.h"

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
#include "simple_boundary.h"
#include "surface_curve.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
namespace b = sweep_bounds;
using I = b::Interval;
ParseError Failure(const char* message) {
  return {ErrorCode::kUnsupportedFormat, 0, message};
}
ParseError Limit() {
  return {ErrorCode::kResourceLimit, 0,
          "Spline region certificate work budget exhausted"};
}
double Length(Vector3 a) { return std::hypot(a.x, a.y, a.z); }
I Hull(I a, I c) { return {std::min(a.low, c.low), std::max(a.high, c.high)}; }

// --- Edges as splines -------------------------------------------------------
struct Edge {
  NurbsCurveGeometry curve;
  bool reversed;
};
void Append(NurbsCurveGeometry& c, Vector3 p) {
  c.controls.values.insert(c.controls.values.end(), {p.x, p.y, p.z});
}
void Finish(NurbsCurveGeometry& c) {
  c.axis.degree = 3;
  c.axis.multiplicities.assign(c.axis.knots.size(), 3);
  c.axis.multiplicities.front() = c.axis.multiplicities.back() = 4;
  c.controls.dimension = 3;
  c.axis.control_count = static_cast<uint32_t>(c.controls.values.size() / 3);
}
// The cubic Hermite interpolant of a conic has at most the error r h^4 / 384
// with the largest radius r and the angle h of a span.
Result<Edge> SplineEdge(const PlanarCurve& c, double allowance,
                        uint64_t& checks) {
  using Return = Result<Edge>;
  if (!c.geometry || !std::isfinite(c.start) || !std::isfinite(c.end) ||
      c.start == c.end)
    return Return::Err(Failure("Spline region edge interval is invalid"));
  const double low = std::min(c.start, c.end), high = std::max(c.start, c.end);
  Edge out{{}, c.start > c.end};
  if (const auto* spline = std::get_if<NurbsCurveGeometry>(c.geometry)) {
    auto part = RestrictNurbsWire(*spline, low, high, checks);
    if (!part.ok()) return Return::Err(part.error());
    out.curve = std::move(part).value();
    return Return::Ok(std::move(out));
  }
  const auto* circle = std::get_if<CircleGeometry>(c.geometry);
  const auto* ellipse = std::get_if<EllipseGeometry>(c.geometry);
  unsigned count = 1;
  if (circle || ellipse) {
    const double radius = circle ? circle->radius : ellipse->major_radius,
                 angle = std::sqrt(std::sqrt(384 * allowance / radius));
    if (!(angle > 0) || !(high - low <= 2 * std::numbers::pi + 1e-12))
      return Return::Err(Failure("Spline region conic is invalid"));
    constexpr double kMaxSpans = 10000;
    const double spans = std::ceil((high - low) / std::min(angle, .5));
    if (spans > kMaxSpans) return Return::Err(Limit());
    count = static_cast<unsigned>(spans);
  } else if (!std::holds_alternative<LineGeometry>(*c.geometry)) {
    return Return::Err(Failure("Spline region edge basis is unsupported"));
  }
  if (!b::Spend(checks, 16 * uint64_t{count})) return Return::Err(Limit());
  for (unsigned i = 0; i <= count; ++i) {
    const double t = i == count
                         ? high
                         : std::lerp(low, high, static_cast<double>(i) / count);
    const auto at = EvaluateCurve(*c.geometry, t);
    if (!at.ok()) return Return::Err(at.error());
    const auto &p = at.value().position, &d = at.value().first_derivative;
    const double h = (high - low) / count / 3;
    if (i) Append(out.curve, {p.x - h * d.x, p.y - h * d.y, p.z - h * d.z});
    Append(out.curve, p);
    if (i < count)
      Append(out.curve, {p.x + h * d.x, p.y + h * d.y, p.z + h * d.z});
    out.curve.axis.knots.push_back(t);
  }
  Finish(out.curve);
  return Return::Ok(std::move(out));
}

// --- Volume -----------------------------------------------------------------
// One cubic piece in the parameter plane, in the direction of its loop.
using Cubic = std::array<std::array<double, 2>, 4>;
std::array<Cubic, 2> Halves(Cubic c) {
  std::array<Cubic, 2> out;
  for (unsigned level = 0; level < 4; ++level) {
    out[0][level] = c[0];
    out[1][3 - level] = c[3 - level];
    for (unsigned i = 0; i + level < 3; ++i)
      for (unsigned k = 0; k < 2; ++k)
        c[i][k] = std::midpoint(c[i][k], c[i + 1][k]);
  }
  return out;
}
// Encloses the integral of d = (S - origin) . (dS/du x dS/dv) over the region
// left of the loops. With F(u, v), the integral of d along U from the left side
// of the rectangle, it equals the boundary integral of F dv.
class Flux {
 public:
  static Result<Flux> Prepare(const NurbsSurfaceGeometry& surface,
                              const std::array<double, 4>& r, Vector3 origin,
                              const std::array<unsigned, 2>& cells,
                              uint64_t& checks) {
    using Return = Result<Flux>;
    Flux out;
    out.cells_ = cells;
    out.density_.assign(cells[1], std::vector<I>(cells[0]));
    out.before_ = out.density_;
    for (unsigned k = 0; k < 2; ++k) {
      const auto& knots = k ? surface.v.knots : surface.u.knots;
      for (unsigned i = 0; i <= cells[k]; ++i) {
        double at = i == cells[k]
                        ? r[2 * k + 1]
                        : std::lerp(r[2 * k], r[2 * k + 1],
                                    static_cast<double>(i) / cells[k]);
        // Cuts just beside a knot would leave spans of almost no length.
        for (const double knot : knots)
          if (std::abs(at - knot) <= 1e-12 * (knots.back() - knots.front()))
            at = knot;
        out.lines_[k].push_back(at);
      }
    }
    // Each strip has few spans left, so that its cells are cheap.
    for (unsigned i = 0; i < cells[0]; ++i) {
      const auto& u = out.lines_[0];
      const auto strip =
          RestrictNurbsSurface(surface, {u[i], u[i + 1], r[2], r[3]}, checks);
      if (!strip.ok()) return Return::Err(strip.error());
      for (unsigned j = 0; j < cells[1]; ++j) {
        const auto& v = out.lines_[1];
        const auto cell = EncloseNurbsSurface(
            strip.value(), {u[i], u[i + 1], v[j], v[j + 1]}, origin, checks);
        if (!cell.ok()) return Return::Err(cell.error());
        const auto& c = cell.value();
        out.density_[j][i] = b::Dot(c.position, b::Cross(c.u, c.v));
        if (i)
          out.before_[j][i] =
              b::Add(out.before_[j][i - 1],
                     b::Mul(out.density_[j][i - 1],
                            b::Sub(b::Exact(u[i]), b::Exact(u[i - 1]))));
      }
    }
    return Return::Ok(std::move(out));
  }
  bool Add(const Cubic& whole, uint64_t& checks) {
    const double cell_u = (lines_[0].back() - lines_[0].front()) / cells_[0],
                 cell_v = (lines_[1].back() - lines_[1].front()) / cells_[1];
    std::vector<std::pair<Cubic, unsigned>> pending{{whole, 0}};
    while (!pending.empty()) {
      const auto [c, depth] = pending.back();
      pending.pop_back();
      if (!b::Spend(checks, 32)) return false;
      std::array<I, 2> box{b::Exact(c[0][0]), b::Exact(c[0][1])};
      long double path = 0;  // bound of the total variation of v
      for (unsigned i = 1; i < 4; ++i) {
        for (unsigned k = 0; k < 2; ++k)
          box[k] = Hull(box[k], b::Exact(c[i][k]));
        path += std::abs(static_cast<long double>(c[i][1]) - c[i - 1][1]);
      }
      constexpr unsigned kMaxDepth = 12;
      if (depth < kMaxDepth && (box[0].high - box[0].low > cell_u / 2 ||
                                box[1].high - box[1].low > cell_v / 2)) {
        const auto halves = Halves(c);
        pending.push_back({halves[0], depth + 1});
        pending.push_back({halves[1], depth + 1});
        continue;
      }
      const auto f = Potential(box);
      const auto middle = std::midpoint(f.low, f.high),
                 error = (f.high - f.low) / 2 * path * (1 + 1e-12L);
      sum_ = b::Add(sum_,
                    b::Add(b::Mul(b::Exact(middle),
                                  b::Sub(b::Exact(c[3][1]), b::Exact(c[0][1]))),
                           b::Enclose(-error, error)));
    }
    return true;
  }
  I sum() const { return sum_; }

 private:
  // Bounds of F over a box.
  I Potential(const std::array<I, 2>& box) const {
    const auto cells = [&](unsigned k) {
      std::array<unsigned, 2> out{0, cells_[k] - 1};
      while (out[0] < out[1] && lines_[k][out[0] + 1] < box[k].low) ++out[0];
      while (out[1] > out[0] && lines_[k][out[1]] > box[k].high) --out[1];
      return out;
    };
    const auto u = cells(0), v = cells(1);
    I out{b::kInfinity, -b::kInfinity};
    for (unsigned j = v[0]; j <= v[1]; ++j)
      for (unsigned i = u[0]; i <= u[1]; ++i) {
        const auto left = b::Exact(lines_[0][i]);
        const I to{
            std::clamp<long double>(box[0].low, lines_[0][i], lines_[0][i + 1]),
            std::clamp<long double>(box[0].high, lines_[0][i],
                                    lines_[0][i + 1])};
        out = Hull(out, b::Add(before_[j][i],
                               b::Mul(density_[j][i], b::Sub(to, left))));
      }
    return out;
  }
  std::array<unsigned, 2> cells_{};
  std::array<std::vector<double>, 2> lines_;
  std::vector<std::vector<I>> density_, before_;
  I sum_{};
};
struct Curve {
  NurbsCurveGeometry uv;
  bool reversed;
};
// The first or last point of a curve in the direction of its loop.
std::array<double, 2> End(const Curve& c, bool last) {
  const auto& values = c.uv.controls.values;
  return last != c.reversed ? std::array<double, 2>{values[values.size() - 2],
                                                    values[values.size() - 1]}
                            : std::array<double, 2>{values[0], values[1]};
}
Curve Straight(const std::array<double, 2>& a, const std::array<double, 2>& c) {
  Curve line{{}, false};
  line.uv.axis.degree = 3;
  line.uv.axis.control_count = 4;
  line.uv.axis.knots = {0, 1};
  line.uv.axis.multiplicities = {4, 4};
  line.uv.controls.dimension = 2;
  for (const double t : {0., 1. / 3, 2. / 3, 1.})
    for (unsigned k = 0; k < 2; ++k)
      line.uv.controls.values.push_back(std::lerp(a[k], c[k], t));
  return line;
}
// With `band`, the surface is one turn of a closed one, and the two loops run
// from one of its U sides to the other.
Result<NurbsRegion> Validate(std::span<const std::vector<PlanarCurve>> loops,
                             NurbsSurfaceGeometry surface, bool natural_sense,
                             Vector3 volume_origin, double tolerance, bool band,
                             uint64_t& checks) {
  using Return = Result<NurbsRegion>;
  const double conic = tolerance / 64;
  std::vector<std::vector<Curve>> curves;
  constexpr double kInfinity = std::numeric_limits<double>::infinity();
  std::array<double, 4> r{kInfinity, -kInfinity, kInfinity, -kInfinity};
  for (const auto& loop : loops) {
    if (loop.empty())
      return Return::Err(Failure("Spline region loop is empty"));
    curves.emplace_back();
    for (const auto& c : loop) {
      const auto edge = SplineEdge(c, conic, checks);
      if (!edge.ok()) return Return::Err(edge.error());
      auto uv = FitSurfaceCurve(surface, edge.value().curve,
                                tolerance / 4 - conic, checks, band);
      if (!uv.ok()) return Return::Err(uv.error());
      const auto& values = uv.value().controls.values;
      for (std::size_t i = 0; i < values.size(); ++i) {
        const unsigned k = i % 2 ? 2 : 0;
        r[k] = std::min(r[k], values[i]);
        r[k + 1] = std::max(r[k + 1], values[i]);
      }
      curves.back().push_back({std::move(uv).value(), edge.value().reversed});
    }
  }
  if (band) {
    // The ends of the loops lie on opposite sides of the cut.
    auto& first = curves[0];
    auto& second = curves[1];
    const auto there = Straight(End(first.back(), true),
                                End(second.front(), false)),
               back = Straight(End(second.back(), true),
                               End(first.front(), false));
    first.push_back(there);
    first.insert(first.end(), second.begin(), second.end());
    first.push_back(back);
    curves.pop_back();
  }
  // Edges that meet in a collapsed side have different parameters there. The
  // side itself connects them.
  if (const auto side =
          band ? std::nullopt : CollapsedSide(surface, tolerance)) {
    const auto& u = surface.u.knots;
    const auto& v = surface.v.knots;
    const GeometryPayload payload{surface};
    const auto apex = EvaluateSurface(
        payload, *side == 1 || *side == 2 ? u.back() : u.front(),
        *side == 2 || *side == 3 ? v.back() : v.front());
    if (!apex.ok()) return Return::Err(apex.error());
    const auto reaches = [&](const std::array<double, 2>& uv) {
      const auto at = EvaluateSurface(payload, uv[0], uv[1]);
      if (!at.ok()) return false;
      const auto &p = at.value().position, &q = apex.value().position;
      return std::hypot(p.x - q.x, p.y - q.y, p.z - q.z) <= tolerance;
    };
    for (auto& loop : curves)
      for (std::size_t i = 0; i < loop.size(); ++i) {
        const auto a = End(loop[i], true),
                   c = End(loop[(i + 1) % loop.size()], false);
        if (a == c || !reaches(a) || !reaches(c)) continue;
        ++i;
        loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(i),
                    Straight(a, c));
      }
  }
  const std::array<double, 4> domain{
      surface.u.knots.front(), surface.u.knots.back(), surface.v.knots.front(),
      surface.v.knots.back()};
  if (curves.empty() || !(r[0] < r[1]) || !(r[2] < r[3]))
    return Return::Err(Failure("Spline region has no extent"));
  for (unsigned k = 0; k < 4; k += 2) {
    const double margin = 1e-6 * (r[k + 1] - r[k]);
    r[k] = std::max(domain[k], r[k] - margin);
    r[k + 1] = std::min(domain[k + 1], r[k + 1] + margin);
  }
  // The parameter plane with lengths similar to those on the surface.
  const auto center =
      EvaluateSurface(GeometryPayload{surface}, std::midpoint(r[0], r[1]),
                      std::midpoint(r[2], r[3]));
  if (!center.ok()) return Return::Err(center.error());
  const std::array<double, 2> scale{Length(center.value().u_derivative),
                                    Length(center.value().v_derivative)};
  if (!(scale[0] > 0) || !(scale[1] > 0))
    return Return::Err(Failure("Spline region is singular"));
  std::vector<std::vector<GeometryPayload>> plane;
  std::vector<std::vector<PlanarCurve>> boundary;
  for (const auto& loop : curves) {
    auto& lifted = plane.emplace_back();
    for (const auto& c : loop) {
      auto curve = c.uv;
      curve.controls.dimension = 3;
      curve.controls.values.clear();
      for (std::size_t i = 0; i < c.uv.controls.values.size(); i += 2)
        Append(curve, {scale[0] * (c.uv.controls.values[i] - r[0]),
                       scale[1] * (c.uv.controls.values[i + 1] - r[2]), 0});
      lifted.emplace_back(std::move(curve));
    }
    auto& directed = boundary.emplace_back();
    for (std::size_t i = 0; i < loop.size(); ++i) {
      const auto& knots = loop[i].uv.axis.knots;
      directed.push_back({&lifted[i],
                          loop[i].reversed ? knots.back() : knots.front(),
                          loop[i].reversed ? knots.front() : knots.back()});
    }
  }
  const PlaneGeometry uv_plane{{0, 0, 0}, {0, 0, 1}, {1, 0, 0}};
  const auto region = ValidateSimplePlanarRegion(
      boundary, uv_plane, natural_sense, 4 * tolerance, checks);
  if (!region.ok()) return Return::Err(region.error());
  const auto regular =
      CertifyRegularNurbsSurface(surface, r, tolerance, checks, band);
  if (!regular.ok()) return Return::Err(regular.error());
  // Bands can have several turns along V.
  const auto rows = static_cast<unsigned>(surface.v.knots.size() - 1);
  const std::array<unsigned, 2> cells{
      32, band ? std::clamp(4 * rows, 32u, 256u) : 32u};
  auto flux = Flux::Prepare(surface, r, volume_origin, cells, checks);
  if (!flux.ok()) return Return::Err(flux.error());
  auto integral = std::move(flux).value();
  for (const auto& loop : curves) {
    std::vector<Cubic> pieces;
    for (const auto& c : loop) {
      const auto& v = c.uv.controls.values;
      const std::size_t spans = c.uv.axis.knots.size() - 1;
      for (std::size_t i = 0; i < spans; ++i) {
        const auto first = 3 * (c.reversed ? spans - 1 - i : i);
        Cubic piece;
        for (std::size_t k = 0; k < 4; ++k) {
          const auto at = first + (c.reversed ? 3 - k : k);
          piece[k] = {v[2 * at], v[2 * at + 1]};
        }
        pieces.push_back(piece);
      }
    }
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      // Straight connections close the gaps between the edges.
      const auto &a = pieces[i][3], &c = pieces[(i + 1) % pieces.size()][0];
      if (!integral.Add(pieces[i], checks) ||
          !integral.Add({a, a, c, c}, checks))
        return Return::Err(Limit());
    }
  }
  if (!b::Valid(integral.sum()))
    return Return::Err(Failure("Spline region volume is unrepresentable"));
  // The region lies to the right of its loops if the face is reversed.
  NurbsRegion out{{std::move(surface),
                   b::Mul(integral.sum(), b::Exact(natural_sense ? 2 : -2))},
                  region.value().outer_loop};
  return Return::Ok(std::move(out));
}
// --- Bands ------------------------------------------------------------------
NurbsSurfaceGeometry Transposed(const NurbsSurfaceGeometry& s) {
  auto out = s;
  std::swap(out.u, out.v);
  const std::size_t rows = s.u.control_count, columns = s.v.control_count,
                    dimension = s.controls.dimension;
  for (std::size_t i = 0; i < rows; ++i)
    for (std::size_t j = 0; j < columns; ++j)
      std::copy_n(
          s.controls.values.begin() +
              static_cast<std::ptrdiff_t>((i * columns + j) * dimension),
          dimension,
          out.controls.values.begin() +
              static_cast<std::ptrdiff_t>((j * rows + i) * dimension));
  return out;
}
// Whether both U sides are the same curve with the same weights.
bool ClosedU(const NurbsSurfaceGeometry& s, double allowance) {
  const std::size_t row = std::size_t{s.v.control_count} * s.controls.dimension,
                    last = (s.u.control_count - 1) * row;
  for (std::size_t j = 0; j < row; j += s.controls.dimension) {
    const auto *p = &s.controls.values[j], *q = &s.controls.values[last + j];
    const double w = s.controls.rational ? p[3] : 1,
                 x = s.controls.rational ? q[3] : 1;
    if (std::abs(w - x) > 1e-12 * w ||
        !(Length({p[0] / w - q[0] / x, p[1] / w - q[1] / x,
                  p[2] / w - q[2] / x}) <= allowance))
      return false;
  }
  return true;
}
// Three turns of a surface that is closed in U, so that every loop around it
// has continuous parameters if it starts in the second one.
NurbsSurfaceGeometry ThreeTurns(const NurbsSurfaceGeometry& s) {
  auto out = s;
  const std::size_t row = std::size_t{s.v.control_count} * s.controls.dimension;
  const double period = s.u.knots.back() - s.u.knots.front();
  for (unsigned turn = 1; turn < 3; ++turn) {
    out.u.multiplicities.back() = static_cast<uint16_t>(s.u.degree);
    for (std::size_t i = 1; i < s.u.knots.size(); ++i) {
      out.u.knots.push_back(s.u.knots[i] + turn * period);
      out.u.multiplicities.push_back(s.u.multiplicities[i]);
    }
    out.controls.values.insert(
        out.controls.values.end(),
        s.controls.values.begin() + static_cast<std::ptrdiff_t>(row),
        s.controls.values.end());
    out.u.control_count += s.u.control_count - 1;
  }
  return out;
}
// One edge of a loop with sampled parameters U on three turns of the surface.
struct Track {
  PlanarCurve curve;
  std::vector<std::array<double, 2>> samples;  // curve parameter and U
  SurfaceParameterSeed end;
};
}  // namespace

Result<NurbsRegion> ValidateNurbsRegion(
    std::span<const std::vector<PlanarCurve>> loops,
    const NurbsSurfaceGeometry& source, bool natural_sense,
    Vector3 volume_origin, double tolerance, uint64_t& checks) {
  auto surface = PrepareNurbsSurface(source, tolerance);
  if (!surface.ok()) return Result<NurbsRegion>::Err(surface.error());
  // The loops must close without crossing a seam.
  auto open = std::move(surface).value();
  open.u.periodic = open.v.periodic = false;
  open.u.closed = open.v.closed = false;
  return Validate(loops, std::move(open), natural_sense, volume_origin,
                  tolerance, false, checks);
}
Result<NurbsRegion> ValidateNurbsBand(
    std::span<const std::vector<PlanarCurve>> loops,
    const NurbsSurfaceGeometry& source, bool natural_sense,
    Vector3 volume_origin, double tolerance, uint64_t& checks) {
  using Return = Result<NurbsRegion>;
  auto prepared = PrepareNurbsSurface(source, tolerance);
  if (!prepared.ok()) return Return::Err(prepared.error());
  auto surface = std::move(prepared).value();
  surface.u.periodic = surface.v.periodic = false;
  surface.u.closed = surface.v.closed = false;
  if (loops.size() != 2 || loops[0].empty() || loops[1].empty())
    return Return::Err(Failure("Spline bands need two loops"));
  const bool transposed = !ClosedU(surface, tolerance / 1024);
  const auto closed = transposed ? Transposed(surface) : surface;
  if (transposed && !ClosedU(closed, tolerance / 1024))
    return Return::Err(Failure("Spline bands need a closed surface"));
  const auto turns = ThreeTurns(closed);
  const GeometryPayload payload{turns};
  const double begin = closed.u.knots.front(),
               period = closed.u.knots.back() - begin;
  const auto locate = [&](const PlanarCurve& c, double t,
                          std::optional<SurfaceParameterSeed> seed)
      -> Result<SurfaceParameters> {
    using Located = Result<SurfaceParameters>;
    if (!b::Spend(checks, 4096)) return Located::Err(Limit());
    const auto at = EvaluateCurve(*c.geometry, t);
    if (!at.ok()) return Located::Err(at.error());
    // An exact foot point keeps the cut exact. Edges beside the surface need
    // the coarse limit.
    auto found = Located::Err(Failure("Spline band edge leaves the surface"));
    for (const double limit : {tolerance / 1024, tolerance}) {
      found = seed ? InvertSurface(payload, at.value().position, limit, *seed)
                   : InvertSurface(payload, at.value().position, limit);
      if (found.ok()) break;
    }
    return found;
  };
  // The same point of the surface in the turn that is next to another one.
  const auto beside = [&](double u, double other) {
    return other + std::remainder(u - other, period);
  };
  std::array<std::vector<Track>, 2> tracks;
  std::array<double, 2> winding{};
  for (unsigned l = 0; l < 2; ++l) {
    std::optional<SurfaceParameterSeed> seed;
    double first = 0;
    for (const auto& c : loops[l]) {
      if (!c.geometry || !std::isfinite(c.start) || !std::isfinite(c.end) ||
          c.start == c.end)
        return Return::Err(Failure("Spline band edge interval is invalid"));
      auto& track = tracks[l].emplace_back(Track{c, {}, {}});
      constexpr unsigned kSamples = 32;
      for (unsigned i = 0; i <= kSamples; ++i) {
        const double t =
            i == kSamples
                ? c.end
                : std::lerp(c.start, c.end, static_cast<double>(i) / kSamples);
        auto at = locate(c, t, seed);
        if (!at.ok()) return Return::Err(at.error());
        double u = at.value().u;
        if (!seed) {
          const double turn = (u - begin) / period;
          u = begin + period * (1 + turn - std::floor(turn));
          first = u;
        } else {
          u = beside(u, seed->u);
          if (!(std::abs(u - seed->u) < period / 4))
            return Return::Err(
                Failure("Spline band edge jumps around the surface"));
        }
        seed = SurfaceParameterSeed{std::clamp(u, begin, begin + 3 * period),
                                    at.value().v};
        track.samples.push_back({t, u});
      }
      track.end = *seed;
    }
    winding[l] = (seed->u - first) / period;
  }
  if (!(std::abs(std::abs(winding[0]) - 1) < 1e-3) ||
      !(std::abs(winding[0] + winding[1]) < 1e-3))
    return Return::Err(
        Failure("Spline band loops must wind once in opposite directions"));
  // Cut where every loop crosses once, away from the ends of its edges.
  const auto level = [&](double u, double cut) {
    return std::floor((u - cut) / period);
  };
  constexpr unsigned kCuts = 16;
  std::optional<double> cut;
  double best = 0;
  for (unsigned i = 0; i < kCuts; ++i) {
    const double at = begin + period * (i + .5) / kCuts;
    double clear = period;
    for (const auto& loop : tracks) {
      unsigned crossings = 0;
      for (const auto& track : loop) {
        for (const auto* sample :
             {&track.samples.front(), &track.samples.back()})
          clear = std::min(clear,
                           std::abs(std::remainder((*sample)[1] - at, period)));
        for (std::size_t k = 1; k < track.samples.size(); ++k)
          crossings += level(track.samples[k - 1][1], at) !=
                       level(track.samples[k][1], at);
      }
      if (crossings != 1) clear = 0;
    }
    if (clear > best) {
      best = clear;
      cut = at;
    }
  }
  if (!cut || best < 1e-3 * period)
    return Return::Err(
        Failure("Spline band has no parameter line that crosses "
                "each loop once"));
  std::vector<std::vector<PlanarCurve>> parts;
  for (const auto& loop : tracks) {
    std::vector<PlanarCurve> before, after;
    bool crossed = false;
    for (const auto& track : loop) {
      std::optional<double> split;
      for (std::size_t k = 1; k < track.samples.size() && !split; ++k) {
        auto [t0, u0] = track.samples[k - 1];
        auto [t1, u1] = track.samples[k];
        if (level(u0, *cut) == level(u1, *cut)) continue;
        SurfaceParameterSeed seed{u0, track.end.v};
        const auto near = locate(track.curve, t0, std::nullopt);
        if (!near.ok()) return Return::Err(near.error());
        seed.v = near.value().v;
        const double from = level(u0, *cut);
        for (unsigned step = 0; step < 60; ++step) {
          const double middle = std::midpoint(t0, t1);
          if (middle == t0 || middle == t1) break;
          const auto at = locate(track.curve, middle, seed);
          if (!at.ok()) return Return::Err(at.error());
          (level(beside(at.value().u, u0), *cut) == from ? t0 : t1) = middle;
        }
        split = t0;
      }
      if (!split) {
        (crossed ? after : before).push_back(track.curve);
        continue;
      }
      before.push_back({track.curve.geometry, track.curve.start, *split});
      after.push_back({track.curve.geometry, *split, track.curve.end});
      crossed = true;
    }
    after.insert(after.end(), before.begin(), before.end());
    parts.push_back(std::move(after));
  }
  const double low = *cut + (*cut + period <= begin + 3 * period ? 0 : -period);
  auto turn = RestrictNurbsSurface(
      turns, {low, low + period, closed.v.knots.front(), closed.v.knots.back()},
      checks);
  if (!turn.ok()) return Return::Err(turn.error());
  // Swapping the parameters turns the natural normal around.
  auto region =
      Validate(parts, std::move(turn).value(), natural_sense != transposed,
               volume_origin, tolerance, true, checks);
  if (!region.ok()) return region;
  auto patch = std::move(region).value().patch;
  if (transposed) patch.volume6 = b::Mul(patch.volume6, b::Exact(-1));
  patch.surface = std::move(surface);
  return Return::Ok({std::move(patch), std::nullopt});
}
}  // namespace openswstep::internal
