// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_section_hatch.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

namespace openswx::internal {
namespace {

constexpr double kInch = 0.0254;
constexpr double kDiagonal = 0.176776695; // 1/8 inch across, along the x axis
constexpr double kMinimumSegmentM = 1e-6;

/// One family of parallel full lines, in inches: direction, the x coordinate
/// of a line on the pattern's x axis, and the distance between the lines.
struct LineFamily {
  double degrees;
  double start_x;
  double spacing;
};

/// The SolidWorks patterns that consist of full lines only. Dashed patterns
/// are left out, so that they are not drawn as something else.
std::span<const LineFamily> PatternLines(uint32_t id) {
  static constexpr std::array<LineFamily, 1> kSingle = {{{45, 0, .125}}};
  static constexpr std::array<LineFamily, 1> kSingleWide = {
      {{45, 0, kDiagonal}}};
  static constexpr std::array<LineFamily, 2> kDouble = {
      {{45, 0, .375}, {45, kDiagonal, .375}}};
  static constexpr std::array<LineFamily, 4> kQuadruple = {
      {{45, 0, .75},
       {45, kDiagonal, .75},
       {45, 2 * kDiagonal, .75},
       {45, 3 * kDiagonal, .75}}};
  static constexpr std::array<LineFamily, 2> kCrossed = {
      {{45, 0, .125}, {135, 0, .125}}};
  switch (id) {
  case 1:  // ANSI31, iron
  case 55: // ISO steel
    return kSingle;
  case 74: // DIN 201 grey cast iron
    return kSingleWide;
  case 2:  // ANSI32, steel
  case 56: // ISO aluminium
  case 75: // DIN 201 malleable cast iron
    return kDouble;
  case 4:  // ANSI34, plastic
  case 76: // DIN 201 steel
    return kQuadruple;
  case 7:  // ANSI37, lead
  case 58: // ISO plastic
    return kCrossed;
  default:
    return {};
  }
}

/// The name is localized, but its standard is not. Some records combine a name
/// with the number of another pattern; which of them counts is unknown.
bool NameMatchesPattern(std::string_view name, uint32_t id) {
  if (id >= 1u && id <= 8u)
    return name.starts_with("ANSI3" + std::to_string(id));
  if (id >= 55u && id <= 58u)
    return name.starts_with("ISO (");
  return id >= 74u && id <= 82u && name.starts_with("DIN 201");
}

uint32_t ReadU32Le(std::span<const uint8_t> data, std::size_t offset) {
  uint32_t value = 0;
  for (std::size_t index = 4u; index-- > 0u;)
    value = value << 8u | data[offset + index];
  return value;
}

double ReadF64Le(std::span<const uint8_t> data, std::size_t offset) {
  const uint64_t value = static_cast<uint64_t>(ReadU32Le(data, offset + 4u))
                             << 32u |
                         ReadU32Le(data, offset);
  return std::bit_cast<double>(value);
}

} // namespace

std::optional<SectionHatch>
ReadSectionHatch(std::span<const uint8_t> definition, std::size_t begin,
                 std::size_t end) {
  constexpr std::array<uint8_t, 3> kMarker = {0xFF, 0xFE, 0xFF};
  constexpr std::size_t kTailBytes = 32u;
  end = std::min(end, definition.size());
  std::optional<SectionHatch> result;
  for (std::size_t offset = begin; offset + 4u <= end; ++offset) {
    if (!std::equal(kMarker.begin(), kMarker.end(),
                    definition.begin() + static_cast<std::ptrdiff_t>(offset)))
      continue;
    const std::size_t length = definition[offset + 3u];
    const std::size_t tail = offset + 4u + length * 2u;
    if (length < 5u || length > 100u || tail + kTailBytes > end)
      continue;
    std::string name;
    for (std::size_t index = offset + 4u; index < tail; index += 2u) {
      // Only the ASCII start of the name is compared.
      name.push_back(definition[index + 1u] == 0u && definition[index] < 0x80u
                         ? static_cast<char>(definition[index])
                         : '?');
    }
    if (!name.starts_with("ANSI3") && !name.starts_with("ISO (") &&
        !name.starts_with("DIN 201") && !name.starts_with("DIN 128"))
      continue;
    // angle, scale, override flag, zero, pattern number, face selection
    const SectionHatch hatch{ReadU32Le(definition, tail + 24u),
                             ReadF64Le(definition, tail),
                             ReadF64Le(definition, tail + 8u)};
    if (!std::isfinite(hatch.angle) || std::abs(hatch.angle) > 7.0 ||
        !std::isfinite(hatch.scale) || hatch.scale < 0.01 ||
        hatch.scale > 1000.0 || ReadU32Le(definition, tail + 16u) > 1u ||
        ReadU32Le(definition, tail + 20u) != 0u)
      continue;
    if (PatternLines(hatch.pattern_id).empty() ||
        !NameMatchesPattern(name, hatch.pattern_id))
      return std::nullopt;
    if (result && (result->pattern_id != hatch.pattern_id ||
                   std::abs(result->angle - hatch.angle) > 1e-9 ||
                   std::abs(result->scale - hatch.scale) > 1e-9))
      return std::nullopt;
    result = hatch;
  }
  return result;
}

std::vector<std::array<Vec2, 2>>
HatchTriangles(const SectionHatch &hatch, Vec2 origin,
               std::span<const std::array<Vec2, 3>> triangles) {
  constexpr double kMaximumLinesPerTriangle = 100000.0;
  std::vector<std::array<Vec2, 2>> result;
  for (const LineFamily &family : PatternLines(hatch.pattern_id)) {
    const double angle =
        family.degrees * std::numbers::pi / 180.0 + hatch.angle;
    const Vec2 along{std::cos(angle), std::sin(angle)};
    const Vec2 across{-along.y, along.x};
    const double spacing = family.spacing * kInch * hatch.scale;
    const double start = -std::sin(family.degrees * std::numbers::pi / 180.0) *
                         family.start_x * kInch * hatch.scale;
    // Line number -> covered intervals along the line.
    std::map<int64_t, std::vector<std::pair<double, double>>> covered;
    for (const std::array<Vec2, 3> &triangle : triangles) {
      std::array<Vec2, 3> local; // x along the lines, y across them
      for (std::size_t index = 0; index < 3u; ++index) {
        const Vec2 delta{triangle[index].x - origin.x,
                         triangle[index].y - origin.y};
        local[index] = {delta.x * along.x + delta.y * along.y,
                        delta.x * across.x + delta.y * across.y - start};
      }
      const auto [low, high] =
          std::minmax({local[0].y, local[1].y, local[2].y});
      const double first = std::ceil(low / spacing);
      const double last = std::floor(high / spacing);
      if (!(last - first < kMaximumLinesPerTriangle) || std::abs(first) > 1e9 ||
          std::abs(last) > 1e9)
        continue;
      for (double number = first; number <= last; ++number) {
        const double level = number * spacing;
        double from = INFINITY;
        double to = -INFINITY;
        for (std::size_t index = 0; index < 3u; ++index) {
          const Vec2 a = local[index];
          const Vec2 b = local[(index + 1u) % 3u];
          if (a.y == b.y || std::min(a.y, b.y) > level ||
              std::max(a.y, b.y) < level)
            continue;
          const double x = a.x + (b.x - a.x) * (level - a.y) / (b.y - a.y);
          from = std::min(from, x);
          to = std::max(to, x);
        }
        if (to > from)
          covered[static_cast<int64_t>(number)].push_back({from, to});
      }
    }
    for (auto &[number, intervals] : covered) {
      std::sort(intervals.begin(), intervals.end());
      const double level = static_cast<double>(number) * spacing + start;
      const auto emit = [&](double from, double to) {
        if (to - from < kMinimumSegmentM)
          return;
        const auto point = [&](double x) {
          return Vec2{origin.x + along.x * x + across.x * level,
                      origin.y + along.y * x + across.y * level};
        };
        result.push_back({point(from), point(to)});
      };
      auto [from, to] = intervals.front();
      for (const auto &[next_from, next_to] : intervals) {
        if (next_from > to + kMinimumSegmentM) {
          emit(from, to);
          from = next_from;
          to = next_to;
        } else {
          to = std::max(to, next_to);
        }
      }
      emit(from, to);
    }
  }
  return result;
}

} // namespace openswx::internal
