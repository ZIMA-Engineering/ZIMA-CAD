// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "evaluate_internal.h"

namespace openparasolid::internal {
namespace {
using Vector = std::array<long double, 3>;
ParseError Invalid(const char* message) {
  return {ErrorCode::kInvalidRecord, 0, message};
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
double Distance(Vector3 a, Vector3 b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
}  // namespace

Result<SurfaceEvaluation> EvaluateNurbsOffset(
    const NurbsSurfaceGeometry& surface, double distance, double u, double v) {
  const auto sample = EvaluateNurbsCurvature(surface, u, v);
  if (!sample.ok()) return Result<SurfaceEvaluation>::Err(sample.error());
  const auto& s = sample.value();
  const auto du = Read(s.first.u_derivative), dv = Read(s.first.v_derivative);
  auto normal = Cross(du, dv);
  const long double length = std::hypot(normal[0], normal[1], normal[2]);
  if (!std::isfinite(length) || length == 0)
    return Result<SurfaceEvaluation>::Err(
        Invalid("Offset B-surface has no normal at this point"));
  for (auto& x : normal) x /= length;
  // The derivative of the unit normal is the tangential part of that of the
  // cross product, divided by its length.
  const auto moved = [&](const Vector& along, const Vector& a,
                         const Vector& b) {
    const auto x = Cross(a, dv), y = Cross(du, b);
    const Vector change{x[0] + y[0], x[1] + y[1], x[2] + y[2]};
    const auto inside = Dot(change, normal);
    Vector out{};
    for (unsigned i = 0; i < 3; ++i)
      out[i] = along[i] + distance * (change[i] - inside * normal[i]) / length;
    return out;
  };
  const auto p = Read(s.first.position);
  Vector position{};
  for (unsigned i = 0; i < 3; ++i) position[i] = p[i] + distance * normal[i];
  const SurfaceEvaluation out{Write(position),
                              Write(moved(du, Read(s.uu), Read(s.uv))),
                              Write(moved(dv, Read(s.uv), Read(s.vv)))};
  for (const auto& vector : {out.position, out.u_derivative, out.v_derivative})
    if (!std::isfinite(vector.x) || !std::isfinite(vector.y) ||
        !std::isfinite(vector.z))
      return Result<SurfaceEvaluation>::Err(
          Invalid("Offset B-surface point is not representable"));
  return Result<SurfaceEvaluation>::Ok(out);
}

Result<SurfaceParameters> InvertNurbsOffset(
    const NurbsSurfaceGeometry& surface, double distance, Vector3 point,
    double tolerance, std::optional<SurfaceParameterSeed> seed) {
  using Return = Result<SurfaceParameters>;
  if (!std::isfinite(point.x) || !std::isfinite(point.y) ||
      !std::isfinite(point.z) || !std::isfinite(tolerance) || tolerance < 0)
    return Return::Err({ErrorCode::kInvalidOptions, 0,
                        "Offset inversion requires a finite point and "
                        "tolerance"});
  const auto domain = NurbsSurfaceDomain(surface);
  if (!domain.ok()) return Return::Err(domain.error());
  const auto& r = domain.value();
  auto reach = r;
  constexpr double kReach = 4;
  if (!surface.u.closed) {
    reach[0] -= kReach * (r[1] - r[0]);
    reach[1] += kReach * (r[1] - r[0]);
  }
  if (!surface.v.closed) {
    reach[2] -= kReach * (r[3] - r[2]);
    reach[3] += kReach * (r[3] - r[2]);
  }
  std::optional<ParseError> failure;
  const auto solve = [&](double u,
                         double v) -> std::optional<SurfaceParameters> {
    u = std::clamp(u, reach[0], reach[1]);
    v = std::clamp(v, reach[2], reach[3]);
    auto sample = EvaluateNurbsOffset(surface, distance, u, v);
    if (!sample.ok()) {
      failure = sample.error();
      return std::nullopt;
    }
    double error = Distance(sample.value().position, point);
    constexpr unsigned kSteps = 40;
    for (unsigned step = 0; step < kSteps; ++step) {
      const auto a = Read(sample.value().u_derivative),
                 b = Read(sample.value().v_derivative),
                 p = Read(sample.value().position), q = Read(point);
      const Vector d{q[0] - p[0], q[1] - p[1], q[2] - p[2]};
      const auto aa = Dot(a, a), ab = Dot(a, b), bb = Dot(b, b), ad = Dot(a, d),
                 bd = Dot(b, d), determinant = aa * bb - ab * ab;
      if (!std::isfinite(determinant) || determinant <= 0) break;
      const auto du = (ad * bb - bd * ab) / determinant,
                 dv = (bd * aa - ad * ab) / determinant;
      bool better = false;
      long double factor = 1;
      for (unsigned trial = 0; trial < 12; ++trial, factor /= 2) {
        const double x = std::clamp(static_cast<double>(u + factor * du),
                                    reach[0], reach[1]),
                     y = std::clamp(static_cast<double>(v + factor * dv),
                                    reach[2], reach[3]);
        if (x == u && y == v) break;
        auto next = EvaluateNurbsOffset(surface, distance, x, y);
        if (!next.ok()) continue;
        const double remaining = Distance(next.value().position, point);
        if (!(remaining < error)) continue;
        u = x;
        v = y;
        error = remaining;
        sample = std::move(next);
        better = true;
        break;
      }
      if (!better) break;
    }
    return SurfaceParameters{u, v, error};
  };
  if (seed) {
    const auto found = solve(seed->u, seed->v);
    if (found && found->residual <= tolerance) return Return::Ok(*found);
  }
  // Starts next to the closest points of a grid on the knot spans.
  const auto samples = [](const SplineAxis& axis, double low, double high,
                          unsigned parts) {
    std::vector<double> out;
    for (std::size_t i = 0; i + 1 < axis.knots.size(); ++i) {
      const double a = std::max(axis.knots[i], low),
                   b = std::min(axis.knots[i + 1], high);
      if (!(a < b)) continue;
      for (unsigned k = 0; k < parts; ++k)
        out.push_back(std::lerp(a, b, (k + .5) / parts));
    }
    return out;
  };
  struct Start {
    double distance, u, v;
  };
  double closest = std::numeric_limits<double>::infinity();
  // The middles of the spans nearly always suffice; the fine grid costs much
  // more.
  for (const bool fine : {false, true}) {
    const auto us = samples(surface.u, r[0], r[1],
                            fine ? surface.u.degree + 2 : 1),
               vs = samples(surface.v, r[2], r[3],
                            fine ? surface.v.degree + 2 : 1);
    constexpr std::size_t kMaxSamples = 20000;
    if (us.size() * vs.size() > kMaxSamples)
      return Return::Err({ErrorCode::kResourceLimit, 0,
                          "Offset inversion exceeds its sample limit"});
    std::vector<Start> starts;
    for (const double u : us)
      for (const double v : vs) {
        const auto sample = EvaluateNurbsOffset(surface, distance, u, v);
        if (!sample.ok()) {
          failure = sample.error();
          continue;
        }
        starts.push_back({Distance(sample.value().position, point), u, v});
      }
    std::sort(starts.begin(), starts.end(), [](const Start& a, const Start& b) {
      return a.distance < b.distance;
    });
    const std::size_t tries = fine ? 8 : 3;
    for (std::size_t i = 0; i < std::min(starts.size(), tries); ++i) {
      const auto found = solve(starts[i].u, starts[i].v);
      if (!found) continue;
      if (found->residual <= tolerance) return Return::Ok(*found);
      closest = std::min(closest, found->residual);
    }
  }
  if (!std::isfinite(closest) && failure) return Return::Err(*failure);
  return Return::Err(Invalid("Point is not on the offset B-surface"));
}
}  // namespace openparasolid::internal
