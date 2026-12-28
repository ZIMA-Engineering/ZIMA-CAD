// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_broken_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace openswx::internal {
namespace {

constexpr double kToleranceM = 1e-7;

double ReadF64(std::span<const uint8_t> data, std::size_t offset) {
  uint64_t bits = 0u;
  for (std::size_t byte = 8u; byte-- > 0u;)
    bits = bits << 8u | data[offset + byte];
  double value = 0.0;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

bool Equal(double a, double b) { return std::abs(a - b) < kToleranceM; }

/// The part between two break lines, relative to the center of the view.
struct Break {
  bool along_y = false;
  double start = 0.0;
  double end = 0.0;
};

// Two positions and a byte 1, then the ends of both break lines, a zero and
// twice -1. All points have three coordinates, of which the last one is 0.
constexpr std::size_t kBreakBytes = 157u;

std::optional<Break> ReadBreak(std::span<const uint8_t> data) {
  constexpr std::size_t kFlag = 48u;
  constexpr std::size_t kLines = 49u;
  constexpr std::size_t kEnd = 145u;
  if (data.size() < kBreakBytes || data[kFlag] != 1u) return std::nullopt;
  for (std::size_t byte = kEnd; byte < kBreakBytes; ++byte) {
    if (data[byte] != (byte < kEnd + 4u ? 0u : 0xFFu)) return std::nullopt;
  }
  constexpr double kMaximumM = 1e3;
  std::array<Vec2, 6> points{};
  for (std::size_t index = 0; index < points.size(); ++index) {
    const std::size_t offset =
        index < 2u ? index * 24u : kLines + (index - 2u) * 24u;
    points[index] = {ReadF64(data, offset), ReadF64(data, offset + 8u)};
    if (!(std::abs(points[index].x) < kMaximumM) ||
        !(std::abs(points[index].y) < kMaximumM) ||
        ReadF64(data, offset + 16u) != 0.0)
      return std::nullopt;
  }
  Break result;
  result.along_y = points[0].x == 0.0 && points[1].x == 0.0;
  const auto along = [&](Vec2 point) {
    return result.along_y ? point.y : point.x;
  };
  const double first = along(points[0]);
  const double second = along(points[1]);
  if (Equal(first, second) || !Equal(along(points[2]), first) ||
      !Equal(along(points[3]), first) || !Equal(along(points[4]), second) ||
      !Equal(along(points[5]), second))
    return std::nullopt;
  result.start = std::min(first, second);
  result.end = std::max(first, second);
  return result;
}

struct WholeView {
  Rect2 bounds;
  double gap = 0.0;
};

// Some fields behind the placement are the unbroken rectangle, a zero, the
// number -1, 19 bytes and the gap between the pieces.
std::optional<WholeView> ReadWholeView(std::span<const uint8_t> definition,
                                       const DrawingViewPlacement& placement,
                                       bool along_y) {
  constexpr std::size_t kPlacementBytes = 88u;
  constexpr std::size_t kSearchBytes = 2048u;
  constexpr std::size_t kMinusOne = 33u;
  constexpr std::size_t kGap = 60u;
  constexpr double kMaximumGapM = 0.2;
  const Rect2& clip = placement.clip_bounds;
  const std::size_t begin =
      static_cast<std::size_t>(placement.source_offset) + kPlacementBytes;
  const std::size_t end = std::min(definition.size(), begin + kSearchBytes);
  for (std::size_t offset = begin; offset + kGap + 8u <= end; ++offset) {
    if (ReadF64(definition, offset + kMinusOne) != -1.0) continue;
    const Rect2 bounds{
        {ReadF64(definition, offset), ReadF64(definition, offset + 8u)},
        {ReadF64(definition, offset + 16u), ReadF64(definition, offset + 24u)}};
    const double gap = ReadF64(definition, offset + kGap);
    if (!(gap > 0.0 && gap < kMaximumGapM)) continue;
    const bool same_across = along_y ? Equal(bounds.min.x, clip.min.x) &&
                                           Equal(bounds.max.x, clip.max.x)
                                     : Equal(bounds.min.y, clip.min.y) &&
                                           Equal(bounds.max.y, clip.max.y);
    if (same_across) return WholeView{bounds, gap};
  }
  return std::nullopt;
}

}  // namespace

std::optional<BrokenView> ReadBrokenView(
    std::span<const uint8_t> definition,
    const DrawingViewPlacement& placement) {
  std::vector<Break> breaks;
  const std::size_t end = std::min(
      definition.size(), static_cast<std::size_t>(placement.source_offset));
  for (std::size_t offset = static_cast<std::size_t>(placement.name_offset);
       offset + kBreakBytes <= end; ++offset) {
    const auto found = ReadBreak(definition.subspan(offset, kBreakBytes));
    if (!found) continue;
    breaks.push_back(*found);
    offset += kBreakBytes - 1u;
  }
  if (breaks.empty()) return std::nullopt;
  const bool along_y = breaks.front().along_y;
  if (std::any_of(breaks.begin(), breaks.end(),
                  [&](const Break& item) { return item.along_y != along_y; }))
    return std::nullopt;
  std::sort(breaks.begin(), breaks.end(),
            [](const Break& a, const Break& b) { return a.start < b.start; });
  const auto whole = ReadWholeView(definition, placement, along_y);
  if (!whole) return std::nullopt;

  const auto along = [&](Vec2 point) { return along_y ? point.y : point.x; };
  const double center = along(placement.center);
  const double whole_end = along(whole->bounds.max);
  double from = along(whole->bounds.min);
  double place = along(placement.clip_bounds.min);
  BrokenView view{whole->bounds, {}};
  const auto add = [&](double to) {
    if (!(to > from)) return false;
    ViewPiece piece{placement.clip_bounds, {}};
    (along_y ? piece.bounds.min.y : piece.bounds.min.x) = place;
    (along_y ? piece.bounds.max.y : piece.bounds.max.x) = place + to - from;
    (along_y ? piece.shift.y : piece.shift.x) = place - from;
    view.pieces.push_back(piece);
    place += to - from;
    return true;
  };
  for (const Break& item : breaks) {
    if (!add(center + item.start)) return std::nullopt;
    from = center + item.end;
    place += whole->gap;
  }
  if (!add(whole_end) || !Equal(place, along(placement.clip_bounds.max)))
    return std::nullopt;
  return view;
}

}  // namespace openswx::internal
