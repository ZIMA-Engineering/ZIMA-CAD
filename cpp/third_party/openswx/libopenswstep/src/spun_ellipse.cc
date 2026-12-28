// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "spun_ellipse.h"

#include <array>
#include <cmath>
#include <utility>

#include "openparasolid/evaluate.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
using Vec = std::array<long double, 3>;
Vec Components(Vector3 p) { return {p.x, p.y, p.z}; }
Vec Cross(Vec a, Vec b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}
long double Dot(Vec a, Vec b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
long double Norm(Vec v) { return std::hypot(v[0], v[1], v[2]); }
Vector3 Narrow(Vec v) {
  return {static_cast<double>(v[0]), static_cast<double>(v[1]),
          static_cast<double>(v[2])};
}
Vector3 Negative(Vector3 v) { return {-v.x, -v.y, -v.z}; }
Result<EllipticRing> Unsupported(const char* message) {
  return Result<EllipticRing>::Err({ErrorCode::kUnsupportedFormat, 0, message});
}
}  // namespace
Result<EllipticRing> RecognizeSpunEllipse(const SpunSurfaceGeometry& spun,
                                          const EllipseGeometry& ellipse,
                                          double tolerance) {
  using Return = Result<EllipticRing>;
  if (!std::isfinite(tolerance) || tolerance <= 0)
    return Return::Err({ErrorCode::kInvalidOptions, 0,
                        "Spun ellipse tolerance must be positive and finite"});
  if (spun.start_parameter || spun.end_parameter)
    return Unsupported("Bounded spun profiles need parameter-domain mapping");
  // Reuse the reader's complete ellipse-frame validation.
  const auto sample = EvaluateCurve(GeometryPayload{ellipse}, 0);
  if (!sample.ok()) return Return::Err(sample.error());
  auto axis = Components(spun.axis);
  const auto base = Components(spun.base);
  const auto length = Norm(axis);
  constexpr long double kFrameTolerance = 1e-10L;
  if (!std::isfinite(length) || std::abs(length - 1) > kFrameTolerance ||
      !std::isfinite(Norm(base)))
    return Return::Err({ErrorCode::kInvalidRecord, 0,
                        "Spun ellipse axis must be finite and unit length"});
  for (auto& value : axis) value /= length;
  const auto normal = Components(ellipse.normal);
  Vec relative{}, center{};
  for (std::size_t i = 0; i < 3; ++i)
    relative[i] = Components(ellipse.center)[i] - base[i];
  const auto height = Dot(relative, axis);
  for (std::size_t i = 0; i < 3; ++i) center[i] = base[i] + height * axis[i];
  auto side = Cross(axis, normal);
  const auto scale = Norm(side);
  if (scale < .5L) return Unsupported("Spun ellipse plane crosses the axis");
  for (auto& value : side) value /= scale;
  auto major = Dot(relative, side);
  if (major < 0) {
    major = -major;
    for (auto& value : side) value = -value;
  }
  const auto along = std::abs(Dot(Components(ellipse.x_axis), axis));
  const auto across = std::abs(Dot(Components(ellipse.x_axis), side));
  const bool axial = along > across;
  const auto reach = major + std::abs(Dot(relative, normal)) +
                     ellipse.major_radius + ellipse.minor_radius;
  const auto tilt = std::abs(Dot(normal, axis)) + (axial ? across : along) +
                    std::abs(length - 1);
  // Bounds the displacement of the whole generator by the aligned frame.
  if (!std::isfinite(reach) || tilt > kFrameTolerance ||
      4 * reach * tilt > tolerance)
    return Unsupported("Spun ellipse is not aligned with the axis");
  EllipticRing out;
  const double radial = axial ? ellipse.minor_radius : ellipse.major_radius;
  out.axial_radius = axial ? ellipse.major_radius : ellipse.minor_radius;
  if (radial <= tolerance || out.axial_radius <= tolerance ||
      major - radial <= tolerance)
    return Unsupported("Spun ellipse does not generate a regular ring");
  out.torus = {Narrow(center), Narrow(axis), static_cast<double>(major), radial,
               Narrow(side)};
  out.plane_offset = static_cast<double>(Dot(relative, normal));
  out.same_normal = Dot(normal, Cross(axis, side)) > 0;
  // STEP takes the rotation first and the generator second.
  out.step_axis = out.same_normal ? Negative(out.torus.axis) : out.torus.axis;
  out.generator = ellipse;
  if (ellipse.major_radius < ellipse.minor_radius) {
    // A quarter turn of the frame orders the radii and keeps the direction.
    out.generator.x_axis = Narrow(Cross(normal, Components(ellipse.x_axis)));
    std::swap(out.generator.major_radius, out.generator.minor_radius);
  }
  return Return::Ok(std::move(out));
}
}  // namespace openswstep::internal
