// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_detail_outline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace openswx::internal {
namespace {

constexpr std::string_view kClass = "moDetailCircle_c";
constexpr std::array<uint8_t, 3> kStringMark = {0xFF, 0xFE, 0xFF};
constexpr uint16_t kClassMark = 0xFFFF;

uint16_t ReadU16(std::span<const uint8_t> data, std::size_t offset) {
  return static_cast<uint16_t>(data[offset] | data[offset + 1u] << 8u);
}

double ReadF64(std::span<const uint8_t> data, std::size_t offset) {
  uint64_t bits = 0u;
  for (std::size_t byte = 8u; byte-- > 0u;)
    bits = bits << 8u | data[offset + byte];
  double value = 0.0;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

bool StartsWith(std::span<const uint8_t> data, std::size_t offset,
                std::span<const uint8_t> prefix) {
  return offset <= data.size() && prefix.size() <= data.size() - offset &&
         std::equal(prefix.begin(), prefix.end(),
                    data.begin() + static_cast<std::ptrdiff_t>(offset));
}

// Reads the references to `count` sketch entities: the class, the number of
// the entity, -1 and 0. Returns the end.
std::optional<std::size_t> SkipEntities(std::span<const uint8_t> data,
                                        std::size_t offset, std::size_t count) {
  constexpr std::array<uint8_t, 8> kEnd = {0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
  for (std::size_t index = 0; index < count; ++index) {
    if (offset + 6u > data.size()) return std::nullopt;
    const uint16_t token = ReadU16(data, offset);
    offset += 2u;
    if (token == kClassMark) {
      // The first use contains a schema number and the name.
      const std::size_t length = ReadU16(data, offset + 2u);
      if (ReadU16(data, offset) != 1u || length == 0u || length > 64u)
        return std::nullopt;
      offset += 4u + length;
    } else if ((token & 0x8000u) == 0u) {
      return std::nullopt;
    }
    if (!StartsWith(data, offset + 2u, kEnd)) return std::nullopt;
    offset += 2u + kEnd.size();
  }
  return offset;
}

struct Shape {
  std::size_t entities = 0;
  Vec2 center;
  Vec2 border;
  bool hidden = false;
};

// SolidWorks 2015 and later write an option after the points: the intensity of
// a jagged outline, 0.5 by default, and whether there is no outline at all.
bool IsHidden(std::span<const uint8_t> data, std::size_t points) {
  constexpr std::size_t kIntensity = 89u;
  constexpr std::size_t kNoOutline = 97u;
  if (data.size() - points < kNoOutline + 4u) return false;
  const double intensity = ReadF64(data, points + kIntensity);
  return intensity > 1e-6 && intensity <= 1.0 &&
         ReadU16(data, points + kNoOutline) == 1u &&
         ReadU16(data, points + kNoOutline + 2u) == 0u;
}

// The number of entities, the entities, the center and a point of the border.
std::optional<Shape> ReadShape(std::span<const uint8_t> data,
                               std::size_t offset) {
  constexpr double kMaximumM = 1e3;
  if (offset + 2u > data.size()) return std::nullopt;
  Shape shape;
  shape.entities = ReadU16(data, offset);
  if (shape.entities != 1u && shape.entities != 4u) return std::nullopt;
  const auto points = SkipEntities(data, offset + 2u, shape.entities);
  if (!points || data.size() - *points < 6u * sizeof(double))
    return std::nullopt;
  std::array<double, 6> values{};
  for (std::size_t index = 0; index < values.size(); ++index) {
    values[index] = ReadF64(data, *points + index * sizeof(double));
    if (!(std::abs(values[index]) < kMaximumM)) return std::nullopt;
  }
  if (values[2] != 0.0 || values[5] != 0.0) return std::nullopt;
  shape.center = {values[0], values[1]};
  shape.border = {values[3], values[4]};
  shape.hidden = IsHidden(data, *points);
  return shape;
}

// The center of a circle is a point of the sketch. A single entity can also be
// a spline or an ellipse. It has a center and a point beside it, too, but the
// sketch does not contain them.
bool IsCircle(std::span<const uint8_t> sketch, const Shape& shape) {
  constexpr double kToleranceM = 1e-8;
  for (std::size_t offset = 0; offset + 16u <= sketch.size(); ++offset) {
    if (std::abs(ReadF64(sketch, offset) - shape.center.x) < kToleranceM &&
        std::abs(ReadF64(sketch, offset + 8u) - shape.center.y) < kToleranceM)
      return true;
  }
  return false;
}

// The border point of a rectangle is the middle of a side. The points of the
// sketch tell the length of that side.
std::optional<DetailOutline> FindRectangle(std::span<const uint8_t> sketch,
                                           const Shape& shape) {
  constexpr double kToleranceM = 1e-9;
  const Vec2 middle{shape.border.x - shape.center.x,
                    shape.border.y - shape.center.y};
  const bool horizontal = std::abs(middle.y) < kToleranceM;
  if (horizontal == (std::abs(middle.x) < kToleranceM)) return std::nullopt;
  const double known = std::abs(horizontal ? middle.x : middle.y);
  // Corners relative to the center: along the known axis and across.
  struct Corner {
    bool positive;
    double across;
  };
  std::vector<Corner> corners;
  for (std::size_t offset = 0; offset + 16u <= sketch.size(); ++offset) {
    const double x = ReadF64(sketch, offset) - shape.center.x;
    const double y = ReadF64(sketch, offset + 8u) - shape.center.y;
    const double along = horizontal ? x : y;
    const double across = horizontal ? y : x;
    if (std::abs(std::abs(along) - known) < kToleranceM &&
        std::abs(across) > 1e-6 && std::abs(across) < 1e3)
      corners.push_back({along > 0.0, across});
  }
  std::optional<double> half;
  for (const Corner& corner : corners) {
    const bool has_opposite =
        std::any_of(corners.begin(), corners.end(), [&](const Corner& other) {
          return other.positive != corner.positive &&
                 std::abs(other.across + corner.across) < kToleranceM;
        });
    if (!has_opposite) continue;
    if (half && std::abs(*half - std::abs(corner.across)) > kToleranceM)
      return std::nullopt;
    half = std::abs(corner.across);
  }
  if (!half) return std::nullopt;
  return DetailOutline{false, shape.center, horizontal ? known : *half,
                       horizontal ? *half : known, shape.hidden};
}

using Triangle = std::array<Vec2, 3>;
/// A piece of a curve, whose parameter goes from 0 to 1.
using Span = std::pair<double, double>;

struct Segment {
  Vec2 start;
  Vec2 end;

  Vec2 At(double parameter) const {
    return {start.x + parameter * (end.x - start.x),
            start.y + parameter * (end.y - start.y)};
  }
  double Length() const { return std::hypot(end.x - start.x, end.y - start.y); }
  /// Appends the parameters where the line through `a` and `b` crosses.
  void Cross(Vec2 a, Vec2 b, std::vector<double>& parameters) const {
    const Vec2 normal{b.y - a.y, a.x - b.x};
    const double from = normal.x * (start.x - a.x) + normal.y * (start.y - a.y);
    const double to = normal.x * (end.x - a.x) + normal.y * (end.y - a.y);
    if (from != to) parameters.push_back(from / (from - to));
  }
};

struct Circle {
  Vec2 center;
  double radius = 0.0;

  Vec2 At(double parameter) const {
    const double angle = 2.0 * std::numbers::pi * parameter;
    return {center.x + radius * std::cos(angle),
            center.y + radius * std::sin(angle)};
  }
  double Length() const { return 2.0 * std::numbers::pi * radius; }
  void Cross(Vec2 a, Vec2 b, std::vector<double>& parameters) const {
    const Vec2 normal{b.y - a.y, a.x - b.x};
    const double reach = radius * std::hypot(normal.x, normal.y);
    const double distance =
        normal.x * (a.x - center.x) + normal.y * (a.y - center.y);
    if (!(std::abs(distance) < reach)) return;
    const double middle = std::atan2(normal.y, normal.x);
    const double half = std::acos(distance / reach);
    for (const double angle : {middle - half, middle + half}) {
      const double turns = angle / (2.0 * std::numbers::pi);
      parameters.push_back(turns - std::floor(turns));
    }
  }
};

bool Contains(const Triangle& triangle, Vec2 point) {
  bool left = false;
  bool right = false;
  for (std::size_t corner = 0; corner < triangle.size(); ++corner) {
    const Vec2 a = triangle[corner];
    const Vec2 b = triangle[(corner + 1u) % triangle.size()];
    const double side =
        (b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x);
    left |= side > 0.0;
    right |= side < 0.0;
  }
  return left != right;
}

// Returns the pieces of the curve within any of the triangles, in order.
template <typename Curve>
std::vector<Span> CoveredSpans(const Curve& curve,
                               std::span<const Triangle> triangles) {
  // Neighbouring faces have different points on their common border.
  constexpr double kMaximumGapM = 2e-5;
  constexpr double kMinimumLengthM = 5e-5;
  std::vector<Span> covered;
  std::vector<double> parameters;
  for (const Triangle& triangle : triangles) {
    parameters.assign({0.0, 1.0});
    for (std::size_t corner = 0; corner < triangle.size(); ++corner)
      curve.Cross(triangle[corner], triangle[(corner + 1u) % triangle.size()],
                  parameters);
    std::sort(parameters.begin(), parameters.end());
    for (std::size_t index = 0; index + 1u < parameters.size(); ++index) {
      const double first = parameters[index];
      const double last = parameters[index + 1u];
      if (first >= 0.0 && last <= 1.0 && first < last &&
          Contains(triangle, curve.At((first + last) / 2.0)))
        covered.emplace_back(first, last);
    }
  }
  std::sort(covered.begin(), covered.end());
  const double length = curve.Length();
  std::vector<Span> spans;
  for (const Span& span : covered) {
    if (!spans.empty() &&
        (span.first - spans.back().second) * length <= kMaximumGapM)
      spans.back().second = std::max(spans.back().second, span.second);
    else
      spans.push_back(span);
  }
  std::erase_if(spans, [&](const Span& span) {
    return (span.second - span.first) * length < kMinimumLengthM;
  });
  return spans;
}

// Returns the triangles on the sheet that reach into the view.
std::vector<Triangle> ProjectFaces(const DrawingViewPlacement& placement,
                                   std::span<const FaceTessellation> faces) {
  const auto& m = placement.model_to_view;
  const auto project = [&](Vec3 point) {
    return Vec2{placement.translation.x +
                    placement.scale *
                        (m[0] * point.x + m[3] * point.y + m[6] * point.z),
                placement.translation.y +
                    placement.scale *
                        (m[1] * point.x + m[4] * point.y + m[7] * point.z)};
  };
  const Rect2& bounds = placement.clip_bounds;
  std::vector<Triangle> triangles;
  for (const FaceTessellation& face : faces) {
    for (const auto& indices : face.triangles) {
      if (std::any_of(indices.begin(), indices.end(), [&](uint32_t index) {
            return index >= face.vertices.size();
          }))
        continue;
      const Triangle triangle = {project(face.vertices[indices[0]]),
                                 project(face.vertices[indices[1]]),
                                 project(face.vertices[indices[2]])};
      const auto [left, right] =
          std::minmax({triangle[0].x, triangle[1].x, triangle[2].x});
      const auto [bottom, top] =
          std::minmax({triangle[0].y, triangle[1].y, triangle[2].y});
      if (right > bounds.min.x && left < bounds.max.x && top > bounds.min.y &&
          bottom < bounds.max.y)
        triangles.push_back(triangle);
    }
  }
  return triangles;
}

}  // namespace

std::vector<DetailOutline> ReadDetailOutlines(
    std::span<const uint8_t> definition) {
  // Distances found in the files are up to 700 kB and 300 bytes.
  constexpr std::size_t kMaximumSketchBytes = 1u << 20;
  constexpr std::size_t kMaximumHeaderBytes = 512u;
  std::vector<DetailOutline> outlines;
  const auto found = std::search(definition.begin(), definition.end(),
                                 kClass.begin(), kClass.end());
  if (found == definition.end()) return outlines;
  const std::size_t first =
      static_cast<std::size_t>(found - definition.begin()) + kClass.size();
  if (first + 2u > definition.size()) return outlines;
  // The name follows the class and the token of a second one. Later objects
  // have a token for their class, too.
  const uint16_t name_token = ReadU16(definition, first);
  for (std::size_t offset = first; offset + 6u <= definition.size(); ++offset) {
    if (ReadU16(definition, offset) != name_token ||
        !StartsWith(definition, offset + 2u, kStringMark) ||
        (offset != first && (definition[offset - 1u] & 0x80u) == 0u))
      continue;
    const std::size_t header = offset + 6u + 2u * definition[offset + 5u];
    const std::size_t limit =
        std::min(definition.size(), header + kMaximumHeaderBytes);
    for (std::size_t start = header; start < limit; ++start) {
      const auto shape = ReadShape(definition, start);
      if (!shape) continue;
      const std::size_t begin =
          offset > kMaximumSketchBytes ? offset - kMaximumSketchBytes : 0u;
      const auto sketch = definition.subspan(begin, offset - begin);
      if (shape->entities == 1u) {
        const double radius = std::hypot(shape->border.x - shape->center.x,
                                         shape->border.y - shape->center.y);
        if (radius > 0.0 && IsCircle(sketch, *shape))
          outlines.push_back(
              {true, shape->center, radius, radius, shape->hidden});
      } else if (const auto rectangle = FindRectangle(sketch, *shape)) {
        outlines.push_back(*rectangle);
      }
      break;
    }
  }
  return outlines;
}

std::optional<DetailOutline> ClipToOutline(
    std::span<const DetailOutline> outlines, DrawingViewPlacement& placement) {
  constexpr double kMargin = 1.2;
  constexpr double kToleranceM = 1e-7;
  constexpr double kRelativeTolerance = 0.005;
  constexpr double kMinimumReach = 0.9;
  const Rect2 clip = placement.clip_bounds;
  const auto equal = [](double a, double b) {
    return std::abs(a - b) < kToleranceM;
  };
  std::optional<Rect2> found;
  std::optional<DetailOutline> result;
  for (const DetailOutline& outline : outlines) {
    const Vec2 center{placement.center.x + placement.scale * outline.center.x,
                      placement.center.y + placement.scale * outline.center.y};
    const double width = placement.scale * outline.half_width;
    const double height = placement.scale * outline.half_height;
    if (!(width > 0.0) || !(height > 0.0)) continue;
    const Rect2 bounds{{center.x - width, center.y - height},
                       {center.x + width, center.y + height}};
    // The model can end on every side before the margin does, but it must be
    // larger than the outline somewhere. The distances are relative to the
    // margin.
    const std::array<double, 4> reach = {
        (center.x - clip.min.x) / (kMargin * width),
        (clip.max.x - center.x) / (kMargin * width),
        (center.y - clip.min.y) / (kMargin * height),
        (clip.max.y - center.y) / (kMargin * height)};
    const auto [least, most] = std::minmax_element(reach.begin(), reach.end());
    if (*least < -1.0 || *most > 1.0 + kRelativeTolerance ||
        *most < kMinimumReach)
      continue;
    if (found &&
        (result->round != outline.round || !equal(found->min.x, bounds.min.x) ||
         !equal(found->min.y, bounds.min.y) ||
         !equal(found->max.x, bounds.max.x) ||
         !equal(found->max.y, bounds.max.y)))
      return std::nullopt;
    found = bounds;
    result = outline;
  }
  if (!found) return std::nullopt;
  placement.clip_bounds = *found;
  placement.round_clip = result->round;
  return result;
}

std::optional<LineStyle> FindOutlineStyle(std::span<const DrawingEntity> drawn,
                                          const DrawingViewPlacement& detail,
                                          const DrawingViewPlacement& parent) {
  constexpr double kToleranceM = 1e-6;
  const auto in_parent = [&](Vec2 point) {
    const double scale = parent.scale / detail.scale;
    return Vec2{
        parent.translation.x + scale * (point.x - detail.translation.x),
        parent.translation.y + scale * (point.y - detail.translation.y)};
  };
  const Vec2 low = in_parent(detail.clip_bounds.min);
  const Vec2 high = in_parent(detail.clip_bounds.max);
  const Vec2 center{(low.x + high.x) / 2.0, (low.y + high.y) / 2.0};
  const auto equal = [](double a, double b) {
    return std::abs(a - b) < kToleranceM;
  };
  const auto is_corner = [&](Vec2 point) {
    return (equal(point.x, low.x) || equal(point.x, high.x)) &&
           (equal(point.y, low.y) || equal(point.y, high.y));
  };
  for (const DrawingEntity& entity : drawn) {
    if (detail.round_clip) {
      const auto* arc = std::get_if<Arc2D>(&entity);
      if (arc != nullptr && !arc->filled && equal(arc->center.x, center.x) &&
          equal(arc->center.y, center.y) &&
          equal(std::hypot(arc->start.x - center.x, arc->start.y - center.y),
                (high.x - low.x) / 2.0))
        return arc->style;
    } else if (const auto* line = std::get_if<Line2D>(&entity)) {
      if (is_corner(line->start) && is_corner(line->end) &&
          equal(line->start.x, line->end.x) !=
              equal(line->start.y, line->end.y))
        return line->style;
    }
  }
  return std::nullopt;
}

std::vector<DrawingEntity> DrawOutline(const DrawingViewPlacement& placement,
                                       std::span<const FaceTessellation> faces,
                                       const LineStyle& style) {
  const Rect2& bounds = placement.clip_bounds;
  const std::vector<Triangle> triangles = ProjectFaces(placement, faces);
  const std::string source =
      "Contents/Definition/" + std::string(kClass) + "/" + placement.name;
  std::vector<DrawingEntity> pieces;
  if (placement.round_clip) {
    const Circle circle{{(bounds.min.x + bounds.max.x) / 2.0,
                         (bounds.min.y + bounds.max.y) / 2.0},
                        (bounds.max.x - bounds.min.x) / 2.0};
    std::vector<Span> spans = CoveredSpans(circle, triangles);
    // The first and the last piece of a circle meet.
    if (spans.size() > 1u && spans.front().first <= 0.0 &&
        spans.back().second >= 1.0) {
      spans.front().first = spans.back().first - 1.0;
      spans.pop_back();
    }
    for (const Span& span : spans) {
      const bool whole = span.second - span.first >= 1.0;
      pieces.emplace_back(Arc2D{circle.At(span.first),
                                circle.At(whole ? span.first : span.second),
                                circle.center, 1.0, style, source});
    }
    return pieces;
  }
  const std::array<Vec2, 4> corners = {bounds.min,
                                       {bounds.max.x, bounds.min.y},
                                       bounds.max,
                                       {bounds.min.x, bounds.max.y}};
  for (std::size_t side = 0; side < corners.size(); ++side) {
    const Segment segment{corners[side], corners[(side + 1u) % corners.size()]};
    for (const Span& span : CoveredSpans(segment, triangles))
      pieces.emplace_back(Line2D{segment.At(span.first),
                                 segment.At(span.second), style, source});
  }
  return pieces;
}

}  // namespace openswx::internal
