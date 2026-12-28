// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <utility>

#include "evaluate_internal.h"

namespace openparasolid::internal {
namespace {
using Vector = std::array<long double, 3>;
ParseError Error(const char* message,
                 ErrorCode code = ErrorCode::kInvalidRecord) {
  return {code, 0, message};
}
Vector Components(Vector3 p) { return {p.x, p.y, p.z}; }
long double Dot(const Vector& a, const Vector& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vector Cross(const Vector& a, const Vector& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}
long double Length(const Vector& a) { return std::hypot(a[0], a[1], a[2]); }
bool Representable(long double value) {
  return std::isfinite(value) &&
         std::abs(value) <= std::numeric_limits<double>::max();
}
bool Finite(Vector3 point) {
  return std::isfinite(point.x) && std::isfinite(point.y) &&
         std::isfinite(point.z);
}
double Clamp(const SpunSurfaceGeometry& spun, double u) {
  if (spun.start_parameter) u = std::max(u, *spun.start_parameter);
  if (spun.end_parameter) u = std::min(u, *spun.end_parameter);
  return u;
}
// A pole-to-pole meridian selects one spherical parameter branch. Profiles
// crossing the axis internally remain ambiguous and retain the ring rejection.
Result<SurfaceParameterSeed> SphericalStart(const SpunSurfaceGeometry& spun,
                                            const CircleGeometry& circle,
                                            const Vector& axis, Vector3 point) {
  using Return = Result<SurfaceParameterSeed>;
  constexpr long double kAngleTolerance = 1e-10L;
  constexpr long double kPi = std::numbers::pi_v<long double>;
  const auto x = Components(circle.x_axis);
  const auto y = Cross(Components(circle.normal), x);
  const auto a = Dot(x, axis), b = Dot(y, axis);
  if (!spun.start_parameter || !spun.end_parameter ||
      std::abs(static_cast<long double>(*spun.end_parameter) -
               *spun.start_parameter - kPi) > kAngleTolerance ||
      std::abs(Dot(Components(circle.normal), axis)) > kAngleTolerance)
    return Return::Err(
        Error("Spherical spun inversion requires one pole-to-pole meridian",
              ErrorCode::kUnsupportedFormat));
  const long double first = *spun.start_parameter, last = *spun.end_parameter;
  const auto derivative = [a, b](long double u) {
    return -a * std::sin(u) + b * std::cos(u);
  };
  if (std::abs(derivative(first)) > kAngleTolerance ||
      std::abs(derivative(last)) > kAngleTolerance)
    return Return::Err(Error(
        "Spherical spun inversion requires meridian endpoints at the poles",
        ErrorCode::kUnsupportedFormat));
  const auto target = std::midpoint(first, last);
  const Vector relative{static_cast<long double>(point.x) - circle.center.x,
                        static_cast<long double>(point.y) - circle.center.y,
                        static_cast<long double>(point.z) - circle.center.z};
  const auto height = Dot(relative, axis);
  Vector radial = relative;
  for (std::size_t i = 0; i < 3; ++i) radial[i] -= height * axis[i];
  const auto polar = std::atan2(Length(radial), height);
  long double u = std::atan2(b, a) + (derivative(target) < 0 ? polar : -polar);
  u += std::round((target - u) / (2 * kPi)) * (2 * kPi);
  Vector profile{};
  for (std::size_t i = 0; i < 3; ++i)
    profile[i] = x[i] * std::cos(u) + y[i] * std::sin(u);
  const auto axial = Dot(profile, axis);
  for (std::size_t i = 0; i < 3; ++i) profile[i] -= axial * axis[i];
  const auto v =
      Length(radial) == 0
          ? 0.L
          : std::atan2(Dot(axis, Cross(profile, radial)), Dot(profile, radial));
  if (!Representable(u) || !Representable(v))
    return Return::Err(
        Error("Spherical spun parameters are not representable"));
  return Return::Ok(
      {Clamp(spun, static_cast<double>(u)), static_cast<double>(v)});
}
Result<SurfaceParameterSeed> Start(const SpunSurfaceGeometry& spun,
                                   const CircleGeometry& circle,
                                   Vector3 point) {
  auto axis = Components(spun.axis);
  const long double axis_length = Length(axis);
  // Normalization is only for the initial guess. Refinement uses the actual
  // source evaluator, including accepted non-unit/orthogonal frame residuals.
  for (auto& value : axis) value /= axis_length;
  const Vector center{static_cast<long double>(circle.center.x) - spun.base.x,
                      static_cast<long double>(circle.center.y) - spun.base.y,
                      static_cast<long double>(circle.center.z) - spun.base.z};
  Vector radial = center;
  const long double height = Dot(center, axis);
  for (std::size_t i = 0; i < 3; ++i) radial[i] -= height * axis[i];
  const long double major = Length(radial);
  // Classification supplies a start only. The unmodified source evaluator
  // must still meet the caller's absolute residual tolerance after refinement.
  if (std::isfinite(major) && major <= 1e-10L * circle.radius)
    return SphericalStart(spun, circle, axis, point);
  if (!std::isfinite(major) || major <= circle.radius)
    return Result<SurfaceParameterSeed>::Err(
        Error("Spun inversion requires a regular circular ring",
              ErrorCode::kUnsupportedFormat));
  for (auto& value : radial) value /= major;
  const auto normal = Components(circle.normal);
  constexpr long double kMeridianTolerance = 1e-10L;
  if (std::abs(Dot(normal, axis)) > kMeridianTolerance ||
      std::abs(Dot(normal, radial)) > kMeridianTolerance)
    return Result<SurfaceParameterSeed>::Err(
        Error("Spun circle must lie in a meridian plane",
              ErrorCode::kUnsupportedFormat));
  const auto side = Cross(axis, radial);
  Vector relative{static_cast<long double>(point.x) - circle.center.x,
                  static_cast<long double>(point.y) - circle.center.y,
                  static_cast<long double>(point.z) - circle.center.z};
  // Measure from the circle centre's projection onto the spin axis.
  for (std::size_t i = 0; i < 3; ++i) relative[i] += major * radial[i];
  const long double axial = Dot(relative, axis);
  const long double x = Dot(relative, radial), y = Dot(relative, side);
  const long double radius = std::hypot(x, y);
  Vector meridian{};
  for (std::size_t i = 0; i < 3; ++i)
    meridian[i] = (radius - major) * radial[i] + axial * axis[i];
  const auto profile_x = Components(circle.x_axis);
  const auto profile_y = Cross(normal, profile_x);
  const long double cosine =
      Dot(meridian, profile_x) / Dot(profile_x, profile_x);
  const long double sine = Dot(meridian, profile_y) / Dot(profile_y, profile_y);
  long double u = std::atan2(sine, cosine);
  const long double v = radius == 0 ? 0 : std::atan2(y, x);
  constexpr long double kTurn = 2 * std::numbers::pi_v<long double>;
  long double target = 0;
  if (spun.start_parameter && spun.end_parameter)
    target = std::midpoint(static_cast<long double>(*spun.start_parameter),
                           static_cast<long double>(*spun.end_parameter));
  else if (spun.start_parameter)
    target = static_cast<long double>(*spun.start_parameter) + kTurn / 2;
  else if (spun.end_parameter)
    target = static_cast<long double>(*spun.end_parameter) - kTurn / 2;
  u += std::round((target - u) / kTurn) * kTurn;
  if (!Representable(u) || !Representable(v))
    return Result<SurfaceParameterSeed>::Err(
        Error("Spun inverse parameters are not representable"));
  return Result<SurfaceParameterSeed>::Ok(
      {Clamp(spun, static_cast<double>(u)), static_cast<double>(v)});
}
// An ellipse whose plane is parallel to the axis. The plane may miss the axis:
// the distance to the axis then combines the in-plane distance and this offset.
Result<SurfaceParameterSeed> EllipticStart(const SpunSurfaceGeometry& spun,
                                           const EllipseGeometry& ellipse,
                                           Vector3 point) {
  using Return = Result<SurfaceParameterSeed>;
  constexpr long double kTurn = 2 * std::numbers::pi_v<long double>;
  auto axis = Components(spun.axis);
  const long double axis_length = Length(axis);
  for (auto& value : axis) value /= axis_length;
  const auto normal = Components(ellipse.normal);
  if (std::abs(Dot(normal, axis)) > 1e-10L)
    return Return::Err(Error("Spun ellipse plane must be parallel to the axis",
                             ErrorCode::kUnsupportedFormat));
  auto side = Cross(axis, normal);
  const auto side_length = Length(side);
  for (auto& value : side) value /= side_length;
  const auto x = Components(ellipse.x_axis), y = Cross(normal, x);
  const long double a = ellipse.major_radius, b = ellipse.minor_radius;
  const Vector center{static_cast<long double>(ellipse.center.x) - spun.base.x,
                      static_cast<long double>(ellipse.center.y) - spun.base.y,
                      static_cast<long double>(ellipse.center.z) - spun.base.z};
  auto major = Dot(center, side);
  if (major < 0) {
    major = -major;
    for (auto& value : side) value = -value;
  }
  const auto offset = Dot(center, normal), height = Dot(center, axis);
  const auto extent = std::hypot(a * Dot(x, side), b * Dot(y, side));
  if (!std::isfinite(major) || !(a > 0) || !(b > 0) || major <= extent)
    return Return::Err(Error("Spun inversion requires a regular elliptic ring",
                             ErrorCode::kUnsupportedFormat));
  const Vector relative{static_cast<long double>(point.x) - spun.base.x,
                        static_cast<long double>(point.y) - spun.base.y,
                        static_cast<long double>(point.z) - spun.base.z};
  const auto across = Dot(relative, side), out = Dot(relative, normal);
  const auto radius = std::hypot(across, out);
  const auto inside =
      std::sqrt(std::max(0.L, (radius - offset) * (radius + offset)));
  const auto axial = Dot(relative, axis) - height;
  Vector local{};
  for (std::size_t i = 0; i < 3; ++i)
    local[i] = (inside - major) * side[i] + axial * axis[i];
  auto u = std::atan2(Dot(local, y) / b, Dot(local, x) / a);
  // The spin angle turns the profile point, not its plane, to the point.
  const auto from = std::atan2(Dot(Cross(side, normal), axis) * offset, inside);
  const auto to = std::atan2(Dot(Cross(side, normal), axis) * out, across);
  const auto v = std::remainder(to - from, kTurn);
  long double target = 0;
  if (spun.start_parameter && spun.end_parameter)
    target = std::midpoint(static_cast<long double>(*spun.start_parameter),
                           static_cast<long double>(*spun.end_parameter));
  else if (spun.start_parameter)
    target = static_cast<long double>(*spun.start_parameter) + kTurn / 2;
  else if (spun.end_parameter)
    target = static_cast<long double>(*spun.end_parameter) - kTurn / 2;
  u += std::round((target - u) / kTurn) * kTurn;
  if (!Representable(u) || !Representable(v))
    return Return::Err(Error("Spun inverse parameters are not representable"));
  return Return::Ok(
      {Clamp(spun, static_cast<double>(u)), static_cast<double>(v)});
}
struct Sample {
  SurfaceEvaluation geometry;
  SurfaceParameterSeed uv;
  long double residual;
};
Result<Sample> Probe(const Model& model, NodeId id, Vector3 point,
                     SurfaceParameterSeed uv, uint32_t& remaining) {
  if (!remaining)
    return Result<Sample>::Err(
        Error("Spun inversion evaluation limit", ErrorCode::kResourceLimit));
  --remaining;
  auto value = EvaluateSurface(model, id, uv.u, uv.v);
  if (!value.ok()) return Result<Sample>::Err(value.error());
  const auto& p = value.value().position;
  const long double residual =
      std::hypot(static_cast<long double>(p.x) - point.x,
                 static_cast<long double>(p.y) - point.y,
                 static_cast<long double>(p.z) - point.z);
  if (!std::isfinite(residual))
    return Result<Sample>::Err(Error("Nonfinite spun inversion residual"));
  return Result<Sample>::Ok({value.value(), uv, residual});
}
std::optional<std::array<long double, 2>> Step(const Sample& sample,
                                               Vector3 point) {
  auto a = Components(sample.geometry.u_derivative);
  const auto b = Components(sample.geometry.v_derivative);
  const long double length = Length(a);
  if (!std::isfinite(length) || length == 0) return std::nullopt;
  for (auto& value : a) value /= length;
  const long double projection = Dot(a, b);
  Vector orthogonal{};
  for (std::size_t i = 0; i < 3; ++i) orthogonal[i] = b[i] - projection * a[i];
  const long double perpendicular = Length(orthogonal);
  if (!std::isfinite(perpendicular) || perpendicular == 0) return std::nullopt;
  for (auto& value : orthogonal) value /= perpendicular;
  const auto& p = sample.geometry.position;
  const Vector residual{static_cast<long double>(point.x) - p.x,
                        static_cast<long double>(point.y) - p.y,
                        static_cast<long double>(point.z) - p.z};
  const long double dv = Dot(orthogonal, residual) / perpendicular;
  const long double du = (Dot(a, residual) - projection * dv) / length;
  if (!std::isfinite(du) || !std::isfinite(dv)) return std::nullopt;
  return std::array<long double, 2>{du, dv};
}
Result<SurfaceParameters> Refine(const Model& model, NodeId id,
                                 const SpunSurfaceGeometry& spun, Vector3 point,
                                 double tolerance, SurfaceParameterSeed uv,
                                 uint32_t& remaining) {
  uv.u = Clamp(spun, uv.u);
  auto sample = Probe(model, id, point, uv, remaining);
  if (!sample.ok()) return Result<SurfaceParameters>::Err(sample.error());
  constexpr int kMaxUpdates = 24, kMaxDampingTrials = 8;
  for (int update = 0; update < kMaxUpdates; ++update) {
    if (sample.value().residual <= tolerance)
      return Result<SurfaceParameters>::Ok(
          {sample.value().uv.u, sample.value().uv.v,
           static_cast<double>(sample.value().residual)});
    const auto step = Step(sample.value(), point);
    if (!step)
      return Result<SurfaceParameters>::Err(
          Error("Singular spun inverse step"));
    bool improved = false;
    for (int trial = 0; trial < kMaxDampingTrials; ++trial) {
      const long double factor = std::ldexp(1.L, -trial);
      const long double u = sample.value().uv.u + factor * (*step)[0];
      const long double v = sample.value().uv.v + factor * (*step)[1];
      if (!Representable(u) || !Representable(v)) continue;
      const SurfaceParameterSeed candidate{Clamp(spun, static_cast<double>(u)),
                                           static_cast<double>(v)};
      if (candidate.u == sample.value().uv.u &&
          candidate.v == sample.value().uv.v)
        continue;
      auto next = Probe(model, id, point, candidate, remaining);
      if (!next.ok()) return Result<SurfaceParameters>::Err(next.error());
      if (next.value().residual < sample.value().residual) {
        sample = std::move(next);
        improved = true;
        break;
      }
    }
    if (!improved) break;
  }
  if (sample.value().residual <= tolerance)
    return Result<SurfaceParameters>::Ok(
        {sample.value().uv.u, sample.value().uv.v,
         static_cast<double>(sample.value().residual)});
  return Result<SurfaceParameters>::Err(
      Error("Spun surface point does not match within tolerance"));
}
}  // namespace
Result<SurfaceParameters> InvertSpunSurface(
    const Model& model, NodeId id, Vector3 point, double tolerance,
    std::optional<SurfaceParameterSeed> seed) {
  if (!Finite(point) || !std::isfinite(tolerance) || tolerance < 0 ||
      (seed && (!std::isfinite(seed->u) || !std::isfinite(seed->v))))
    return Result<SurfaceParameters>::Err(
        Error("Invalid spun inversion point, tolerance or seed",
              ErrorCode::kInvalidOptions));
  const auto* node = model.FindNode(id);
  const auto* spun = node && node->geometry
                         ? std::get_if<SpunSurfaceGeometry>(
                               &model.geometry()[*node->geometry].payload)
                         : nullptr;
  if (!spun)
    return Result<SurfaceParameters>::Err(Error("Missing spun surface"));
  const auto* profile = model.FindNode(spun->profile);
  if (!profile)
    return Result<SurfaceParameters>::Err(Error("Missing spun profile"));
  if (profile->node_type != 30 && profile->node_type != 31 &&
      profile->node_type != 32 && profile->node_type != 134)
    return Result<SurfaceParameters>::Err(Error("Invalid spun profile type"));
  if (profile->node_type != 31 && profile->node_type != 32)
    return Result<SurfaceParameters>::Err(
        Error("Spun inversion requires a circle or ellipse profile",
              ErrorCode::kUnsupportedFormat));
  if (!profile->geometry)
    return Result<SurfaceParameters>::Err(
        Error("Untyped spun profile", ErrorCode::kUnsupportedFormat));
  const auto& geometry = model.geometry()[*profile->geometry].payload;
  const auto* circle = std::get_if<CircleGeometry>(&geometry);
  const auto* ellipse = std::get_if<EllipseGeometry>(&geometry);
  if (!circle && !ellipse)
    return Result<SurfaceParameters>::Err(Error("Invalid spun conic payload"));
  const auto profile_sample = EvaluateCurve(geometry, 0);
  if (!profile_sample.ok())
    return Result<SurfaceParameters>::Err(profile_sample.error());
  const auto valid = EvaluateSpunProfile(*spun, profile_sample.value(), 0);
  if (!valid.ok()) return Result<SurfaceParameters>::Err(valid.error());
  const auto initial = circle ? Start(*spun, *circle, point)
                              : EllipticStart(*spun, *ellipse, point);
  if (!initial.ok()) return Result<SurfaceParameters>::Err(initial.error());
  uint32_t remaining = 128;
  if (seed) {
    auto result = Refine(model, id, *spun, point, tolerance, *seed, remaining);
    if (result.ok() || result.error().code != ErrorCode::kInvalidRecord)
      return result;
  }
  return Refine(model, id, *spun, point, tolerance, initial.value(), remaining);
}
}  // namespace openparasolid::internal
