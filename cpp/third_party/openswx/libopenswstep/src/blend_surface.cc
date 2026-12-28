// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "blend_surface.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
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
  return {ErrorCode::kResourceLimit, 0, "Blend surface work budget exhausted"};
}
double Dot(Vector3 a, Vector3 c) { return a.x * c.x + a.y * c.y + a.z * c.z; }
Vector3 Sum(double p, Vector3 a, double q, Vector3 c) {
  return {p * a.x + q * c.x, p * a.y + q * c.y, p * a.z + q * c.z};
}
double Distance(Vector3 a, Vector3 c) {
  return std::hypot(a.x - c.x, a.y - c.y, a.z - c.z);
}
// Homogeneous controls of the arc at one U and their derivatives by U.
using Row = std::array<std::array<double, 4>, 3>;
struct Section {
  double u;
  Row value, change;
  std::array<Vector3, 3> points;  // at V = 0, 1/2 and 1
};
std::array<double, 4> Homogeneous(Vector3 p, double w) {
  return {p.x, p.y, p.z, w};
}
Result<Section> SectionAt(const Model& model, NodeId id, double radius,
                          double u, uint64_t& checks) {
  using Return = Result<Section>;
  if (!b::Spend(checks, 512)) return Return::Err(Limit());
  std::array<SurfaceEvaluation, 3> at{};
  for (unsigned i = 0; i < 3; ++i) {
    const auto sample = EvaluateSurface(model, id, u, i / 2.);
    if (!sample.ok()) return Return::Err(sample.error());
    at[i] = sample.value();
  }
  const auto &first = at[0].position, &middle = at[1].position,
             &last = at[2].position;
  const auto chord = Sum(1, last, -1, first),
             chord_change = Sum(1, at[2].u_derivative, -1, at[0].u_derivative);
  // The half angle of the arc has the sine length / (2 r). Its cosine is the
  // weight of the middle control.
  const double length2 = Dot(chord, chord),
               w2 = 1 - length2 / (4 * radius * radius);
  constexpr double kMinWeight = .02;  // nearly half a turn
  // A blend can end in a point, where the arc has no length.
  if (!std::isfinite(length2) || !(w2 > kMinWeight * kMinWeight))
    return Return::Err(Failure("Blend cross section has no regular arc"));
  const double w = std::sqrt(w2),
               w_change = -Dot(chord, chord_change) / (4 * radius * radius * w);
  // The arc passes `middle` = (first + 2 * control + last) / (2 + 2 w).
  const auto ends = Sum(.5, first, .5, last),
             ends_change = Sum(.5, at[0].u_derivative, .5, at[2].u_derivative);
  const auto control = Sum(1 + w, middle, -1, ends),
             control_change =
                 Sum(1, Sum(w_change, middle, 1 + w, at[1].u_derivative), -1,
                     ends_change);
  Section out{
      u,
      {Homogeneous(first, 1), Homogeneous(control, w), Homogeneous(last, 1)},
      {Homogeneous(at[0].u_derivative, 0),
       Homogeneous(control_change, w_change),
       Homogeneous(at[2].u_derivative, 0)},
      {first, middle, last}};
  for (const auto* row : {&out.value, &out.change})
    for (const auto& c : *row)
      for (const double x : c)
        if (!std::isfinite(x))
          return Return::Err(Failure("Blend cross section is not finite"));
  return Return::Ok(out);
}
// The two inner rows of the cubic between two sections.
std::array<Row, 2> Inner(const Section& a, const Section& c) {
  const double h = (c.u - a.u) / 3;
  std::array<Row, 2> out{a.value, c.value};
  for (unsigned i = 0; i < 3; ++i)
    for (unsigned k = 0; k < 4; ++k) {
      out[0][i][k] += h * a.change[i][k];
      out[1][i][k] -= h * c.change[i][k];
    }
  return out;
}
Vector3 PointOf(const Section& a, const std::array<Row, 2>& inner,
                const Section& c, double s, double t) {
  const double r = 1 - s, q = 1 - t;
  const std::array<double, 4> bu{r * r * r, 3 * r * r * s, 3 * r * s * s,
                                 s * s * s};
  const std::array<double, 3> bv{q * q, 2 * q * t, t * t};
  const std::array<const Row*, 4> rows{&a.value, &inner[0], &inner[1],
                                       &c.value};
  std::array<double, 4> sum{};
  for (unsigned i = 0; i < 4; ++i)
    for (unsigned j = 0; j < 3; ++j)
      for (unsigned k = 0; k < 4; ++k)
        sum[k] += bu[i] * bv[j] * (*rows[i])[j][k];
  return {sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3]};
}
// Whether the spine is a complete conic, whose parameter has a seam.
bool HasPeriodicSpine(const Model& model, NodeId blend) {
  const auto geometry = [&](NodeId id) -> const GeometryPayload* {
    const auto* node = model.FindNode(id);
    return node && node->geometry ? &model.geometry()[*node->geometry].payload
                                  : nullptr;
  };
  const auto* surface = geometry(blend);
  const auto* source =
      surface ? std::get_if<BlendedEdgeGeometry>(surface) : nullptr;
  const auto* spine = source ? geometry(source->spine) : nullptr;
  return spine && (std::holds_alternative<CircleGeometry>(*spine) ||
                   std::holds_alternative<EllipseGeometry>(*spine));
}
}  // namespace

Result<NurbsSurfaceGeometry> FitBlendSurface(const Model& model, NodeId blend,
                                             std::array<double, 2> range,
                                             double allowance,
                                             uint64_t& checks) {
  using Return = Result<NurbsSurfaceGeometry>;
  const auto* node = model.FindNode(blend);
  const auto* source = node && node->geometry
                           ? std::get_if<BlendedEdgeGeometry>(
                                 &model.geometry()[*node->geometry].payload)
                           : nullptr;
  if (!source || !std::isfinite(range[0]) || !std::isfinite(range[1]) ||
      !(range[0] < range[1]) || !std::isfinite(allowance) || allowance <= 0)
    return Return::Err(Failure("Blend surfaces require a blend and a range"));
  const double radius = std::abs(source->ranges[0]), limit = allowance / 8;
  const auto section = [&](double u) {
    return SectionAt(model, blend, radius, u, checks);
  };
  constexpr unsigned kStart = 4, kMaxDepth = 14;
  auto left = section(range[0]);
  if (!left.ok()) return Return::Err(left.error());
  NurbsSurfaceGeometry out;
  out.u.degree = 3;
  out.v.degree = 2;
  out.v.control_count = 3;
  out.v.knots = {0, 1};
  out.v.multiplicities = {3, 3};
  out.controls.dimension = 4;
  out.controls.rational = true;
  const auto append = [&](const Row& row) {
    for (const auto& c : row)
      out.controls.values.insert(out.controls.values.end(), c.begin(), c.end());
  };
  append(left.value().value);
  out.u.knots = {range[0]};
  out.u.multiplicities = {4};
  struct Piece {
    Section a, c;
    unsigned depth;
  };
  for (unsigned i = 0; i < kStart; ++i) {
    const auto right = section(
        i + 1 == kStart ? range[1]
                        : std::lerp(range[0], range[1], (i + 1.) / kStart));
    if (!right.ok()) return Return::Err(right.error());
    std::vector<Piece> pending{{left.value(), right.value(), 0}};
    left = right;
    while (!pending.empty()) {
      const auto piece = pending.back();
      pending.pop_back();
      const auto &a = piece.a, &c = piece.c;
      const auto inner = Inner(a, c);
      const auto middle = section(std::midpoint(a.u, c.u));
      if (!middle.ok()) return Return::Err(middle.error());
      bool close = true;
      for (unsigned k = 0; k < 3 && close; ++k)
        close = Distance(PointOf(a, inner, c, .5, k / 2.),
                         middle.value().points[k]) <= limit;
      // Points between the controls of the arcs, against the blend itself.
      for (const double s : {.2, .5, .8})
        for (const double t : {.2, .7}) {
          if (!close) break;
          if (!b::Spend(checks, 1024)) return Return::Err(Limit());
          close = InvertSurface(model, blend, PointOf(a, inner, c, s, t), limit,
                                SurfaceParameterSeed{std::lerp(a.u, c.u, s), t})
                      .ok();
        }
      if (close) {
        append(inner[0]);
        append(inner[1]);
        append(c.value);
        out.u.knots.push_back(c.u);
        out.u.multiplicities.push_back(3);
        continue;
      }
      if (piece.depth >= kMaxDepth || !(a.u < middle.value().u) ||
          !(middle.value().u < c.u))
        return Return::Err(Failure("Blend surface is not smooth"));
      pending.push_back({middle.value(), c, piece.depth + 1});
      pending.push_back({a, middle.value(), piece.depth + 1});
    }
  }
  out.u.multiplicities.back() = 4;
  out.u.control_count =
      static_cast<uint32_t>(out.controls.values.size() / (4 * 3));
  return Return::Ok(std::move(out));
}
Result<NurbsSurfaceGeometry> FitBlendFace(const Model& model, NodeId blend,
                                          std::span<const PlanarCurve> boundary,
                                          double tolerance, uint64_t& checks) {
  using Return = Result<NurbsSurfaceGeometry>;
  if (boundary.empty())
    return Return::Err(Failure("Blend faces require a boundary"));
  std::array<double, 2> range{std::numeric_limits<double>::infinity(),
                              -std::numeric_limits<double>::infinity()};
  // The boundary may cross the seam of the spine; it continues behind it.
  const bool periodic = HasPeriodicSpine(model, blend);
  std::optional<double> before;
  for (const auto& c : boundary) {
    if (!c.geometry || !std::isfinite(c.start) || !std::isfinite(c.end) ||
        c.start == c.end)
      return Return::Err(Failure("Blend face edge interval is invalid"));
    const double low = std::min(c.start, c.end),
                 high = std::max(c.start, c.end);
    std::vector<double> samples{low};
    if (const auto* spline = std::get_if<NurbsCurveGeometry>(c.geometry)) {
      for (const double knot : spline->axis.knots)
        if (knot > low && knot < high) samples.push_back(knot);
    } else {
      constexpr unsigned kSamples = 32;
      for (unsigned i = 1; i < kSamples; ++i)
        samples.push_back(
            std::lerp(low, high, static_cast<double>(i) / kSamples));
    }
    samples.push_back(high);
    if (c.start > c.end) std::reverse(samples.begin(), samples.end());
    std::optional<SurfaceParameterSeed> seed;
    for (std::size_t i = 0; i < samples.size(); ++i)
      for (const double t :
           {samples[i],
            std::midpoint(samples[i],
                          samples[std::min(i + 1, samples.size() - 1)])}) {
        if (!b::Spend(checks, 1024)) return Return::Err(Limit());
        const auto p = EvaluateCurve(*c.geometry, t);
        if (!p.ok()) return Return::Err(p.error());
        const auto uv = seed ? InvertSurface(model, blend, p.value().position,
                                             tolerance / 4, *seed)
                             : InvertSurface(model, blend, p.value().position,
                                             tolerance / 4);
        if (!uv.ok()) return Return::Err(uv.error());
        double u = uv.value().u;
        if (periodic && before) {
          constexpr double kTurn = 2 * std::numbers::pi;
          u += kTurn * std::round((*before - u) / kTurn);
        }
        before = u;
        seed = SurfaceParameterSeed{u, uv.value().v};
        range = {std::min(range[0], u), std::max(range[1], u)};
      }
  }
  // Curves may bulge between the samples. A spine can end at the face, though.
  const double size = range[1] - range[0];
  for (unsigned end = 0; end < 2; ++end)
    for (double margin = size / 64; margin > size * 1e-6; margin /= 4) {
      const double u = range[end] + (end ? margin : -margin);
      if (!b::Spend(checks, 512)) return Return::Err(Limit());
      if (!EvaluateSurface(model, blend, u, .5).ok()) continue;
      range[end] = u;
      break;
    }
  return FitBlendSurface(model, blend, range, tolerance / 4, checks);
}
}  // namespace openswstep::internal
