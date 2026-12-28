// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_SWEEP_BOUNDS_H_
#define OPENSWSTEP_SRC_SWEEP_BOUNDS_H_
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>

#include "openparasolid/model.h"
namespace openswstep::internal::sweep_bounds {
constexpr auto kInfinity = std::numeric_limits<long double>::infinity();
struct Interval {
  long double low = 0, high = 0;
};
inline Interval Exact(long double x) { return {x, x}; }
inline bool Valid(Interval x) {
  return std::isfinite(x.low) && std::isfinite(x.high) && x.low <= x.high;
}
// Steps of at least one unit in the last place, but at most about two. The
// functions std::nextafter() would take most of the time of all certificates.
// A step |x| * epsilon is not below the distance to the next number, and the
// smallest normal number covers zero and subnormal numbers.
inline long double Step(long double x) {
  return std::abs(x) * std::numeric_limits<long double>::epsilon() +
         std::numeric_limits<long double>::min();
}
inline long double Down(long double x) { return x - Step(x); }
inline long double Up(long double x) { return x + Step(x); }
inline Interval Enclose(long double low, long double high) {
  return {Down(low), Up(high)};
}
inline Interval Unbounded() { return {-kInfinity, kInfinity}; }
inline Interval Add(Interval a, Interval b) {
  if (!Valid(a) || !Valid(b)) return Unbounded();
  return Enclose(a.low + b.low, a.high + b.high);
}
inline Interval Sub(Interval a, Interval b) {
  if (!Valid(a) || !Valid(b)) return Unbounded();
  return Enclose(a.low - b.high, a.high - b.low);
}
inline Interval Mul(Interval a, Interval b) {
  if (!Valid(a) || !Valid(b)) return Unbounded();
  const auto p = a.low * b.low, q = a.low * b.high, r = a.high * b.low,
             s = a.high * b.high;
  const auto low = std::min(std::min(p, q), std::min(r, s)),
             high = std::max(std::max(p, q), std::max(r, s));
  // The factors are finite, so that no product is a NaN.
  if (!std::isfinite(low) || !std::isfinite(high)) return Unbounded();
  return Enclose(low, high);
}
inline Interval Div(Interval a, Interval b) {
  if (b.high < 0) return Div(Mul(a, Exact(-1)), Mul(b, Exact(-1)));
  if (!Valid(a) || !Valid(b) || b.low <= 0) return Unbounded();
  return Mul(a, Enclose(1 / b.high, 1 / b.low));
}
using Vector = std::array<Interval, 3>;
inline Vector Vec(openparasolid::Vector3 p) {
  return {Exact(p.x), Exact(p.y), Exact(p.z)};
}
inline Vector Diff(openparasolid::Vector3 a, openparasolid::Vector3 b) {
  return {Sub(Exact(a.x), Exact(b.x)), Sub(Exact(a.y), Exact(b.y)),
          Sub(Exact(a.z), Exact(b.z))};
}
inline Vector Cross(Vector a, Vector b) {
  Vector out{};
  for (unsigned k = 0; k < 3; ++k)
    out[k] = Sub(Mul(a[(k + 1) % 3], b[(k + 2) % 3]),
                 Mul(a[(k + 2) % 3], b[(k + 1) % 3]));
  return out;
}
inline Interval Dot(Vector a, Vector b) {
  Interval out{};
  for (unsigned k = 0; k < 3; ++k) out = Add(out, Mul(a[k], b[k]));
  return out;
}
inline long double Length(Vector a) {
  long double sum = 0;
  for (auto v : a) {
    if (!Valid(v)) return kInfinity;
    const auto x = std::max(std::abs(v.low), std::abs(v.high));
    sum = Up(sum + Up(x * x));
  }
  return Up(std::sqrt(sum));
}
inline bool Spend(uint64_t& remaining, uint64_t count) {
  if (count > remaining) return false;
  remaining -= count;
  return true;
}
}  // namespace openswstep::internal::sweep_bounds
#endif  // OPENSWSTEP_SRC_SWEEP_BOUNDS_H_
