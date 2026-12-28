// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_area_fill.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>

#include "internal/decompressor.h"
#include "openparasolid/brep.h"
#include "openparasolid/model.h"
#include "openparasolid/schema.h"

namespace openswx::internal {
namespace {

/// Starts a compressed Parasolid body.
constexpr std::array<uint8_t, 16> kBodyMarker = {
    0x23, 0x1D, 0xD5, 0x71, 0xDA, 0x81, 0x48, 0xA2,
    0xA8, 0x58, 0x98, 0xB2, 0x1B, 0x89, 0xEF, 0x99};
constexpr double kBindingTolerance = 1e-8;
constexpr double kMatchTolerance = 1e-7;
constexpr int kCurveSegments = 64;
constexpr uint16_t kBodyNodeType = 12;

uint32_t ReadU32Le(std::span<const uint8_t> data, std::size_t offset) {
  uint32_t value = 0;
  for (std::size_t index = 4; index-- > 0;)
    value = value << 8 | data[offset + index];
  return value;
}

double ReadF64Le(std::span<const uint8_t> data, std::size_t offset) {
  const uint64_t value = static_cast<uint64_t>(ReadU32Le(data, offset + 4))
                             << 32 |
                         ReadU32Le(data, offset);
  return std::bit_cast<double>(value);
}

/// Tells whether the hatch that owns the body at `body` is a solid fill:
///   angle, scale, u32 0, u32 type, i32 pattern, (i32 -2, i32 -1, u32 0,)
///   class tag, u32 0, u8 0, u32 size + 5, u8 0, u32 size, body
bool IsSolidHatch(std::span<const uint8_t> definition, std::size_t body) {
  constexpr std::size_t kPrefix = 14;
  constexpr std::string_view kClass = "skHatchData_c";
  constexpr std::size_t kNewClassTag = 6 + kClass.size();
  if (body < kPrefix) return false;
  const std::size_t prefix = body - kPrefix;
  const uint32_t size = ReadU32Le(definition, body - 4);
  if (ReadU32Le(definition, prefix) != 0 || definition[prefix + 4] != 0 ||
      definition[body - 5] != 0 || size > definition.size() ||
      ReadU32Le(definition, prefix + 5) != size + 5)
    return false;
  // The first object of a class has its name, the others have a number.
  std::size_t tag = 0;
  if (prefix >= kNewClassTag &&
      std::equal(kClass.begin(), kClass.end(),
                 definition.begin() +
                     static_cast<std::ptrdiff_t>(prefix - kClass.size()))) {
    tag = prefix - kNewClassTag;
  } else if (prefix >= 2 && definition[prefix - 1] >= 0x80) {
    tag = prefix - 2;
  } else {
    return false;
  }
  for (const std::size_t extra : {std::size_t{0}, std::size_t{12}}) {
    if (tag < 28 + extra) continue;
    const std::size_t pattern = tag - 4 - extra;
    const uint32_t id = ReadU32Le(definition, pattern);
    if (id != 0xFFFFFFFEu && id != 0xFFFFFFFFu) continue;
    const double angle = ReadF64Le(definition, pattern - 24);
    const double scale = ReadF64Le(definition, pattern - 16);
    return ReadU32Le(definition, pattern - 4) == 1 &&
           ReadU32Le(definition, pattern - 8) == 0 && std::isfinite(angle) &&
           std::abs(angle) < 10 && scale > 1e-6 && scale < 1e6;
  }
  return false;
}

std::optional<openparasolid::Model> ReadModel(
    std::span<const uint8_t> compressed) {
  const auto data = InflateZlb(compressed);
  if (!data) return std::nullopt;
  const auto parsed = openparasolid::SchemaParser::Parse(*data);
  if (!parsed.ok() || !parsed.value().complete) return std::nullopt;
  auto model = openparasolid::ModelBuilder::Build(parsed.value());
  if (!model.ok()) return std::nullopt;
  return std::move(model).value();
}

/// Reads the fill of one planar face.
std::optional<AreaFill> ReadFace(const openparasolid::Model& model,
                                 const openparasolid::FaceTrimming& face) {
  const auto geometry =
      [&](openparasolid::NodeId id) -> const openparasolid::GeometryPayload* {
    const openparasolid::ModelNode* node = model.FindNode(id);
    if (node == nullptr || !node->geometry) return nullptr;
    return &model.geometry()[*node->geometry].payload;
  };
  const auto* surface = geometry(face.surface);
  const auto* plane = surface == nullptr
                          ? nullptr
                          : std::get_if<openparasolid::PlaneGeometry>(surface);
  if (plane == nullptr || std::abs(plane->origin.z) > kBindingTolerance ||
      std::abs(std::abs(plane->normal.z) - 1) > kBindingTolerance)
    return std::nullopt;
  AreaFill fill;
  for (const openparasolid::FaceTrimLoop& loop : face.loops) {
    std::vector<Vec2> points;
    for (const openparasolid::BoundFinGeometry& fin : loop.fins) {
      const auto* curve = geometry(fin.curve);
      const bool straight =
          curve != nullptr &&
          std::holds_alternative<openparasolid::LineGeometry>(*curve);
      const int segments = straight ? 1 : kCurveSegments;
      for (int index = 0; index < segments; ++index) {
        const auto sample = openparasolid::EvaluateBoundFin(
            model, fin, static_cast<double>(index) / segments,
            kBindingTolerance);
        if (!sample.ok()) return std::nullopt;
        const auto& position = sample.value().curve.position;
        points.push_back({position.x, position.y});
        if (index == 0 && loop.fins.size() > 1)
          fill.corners.push_back(points.back());
      }
      if (loop.fins.size() == 1) {
        const auto* circle =
            curve == nullptr
                ? nullptr
                : std::get_if<openparasolid::CircleGeometry>(curve);
        if (circle == nullptr) return std::nullopt;
        fill.rings.push_back(
            {{circle->center.x, circle->center.y}, circle->radius});
      }
    }
    if (points.size() < 3) return std::nullopt;
    fill.loops.push_back(std::move(points));
  }
  if (fill.loops.empty()) return std::nullopt;
  return fill;
}

}  // namespace

std::vector<std::span<const uint8_t>> FindSolidHatchBodies(
    std::span<const uint8_t> definition) {
  std::vector<std::span<const uint8_t>> result;
  auto position = definition.begin();
  while (true) {
    position = std::search(position, definition.end(), kBodyMarker.begin(),
                           kBodyMarker.end());
    if (position == definition.end()) return result;
    const auto body = static_cast<std::size_t>(position - definition.begin());
    ++position;
    if (!IsSolidHatch(definition, body)) continue;
    const std::size_t size = ReadU32Le(definition, body - 4);
    if (size <= definition.size() - body)
      result.push_back(definition.subspan(body, size));
  }
}

std::vector<AreaFill> EvaluateAreaFills(const openparasolid::Model& model) {
  std::vector<AreaFill> result;
  for (const openparasolid::ModelNode& node : model.nodes()) {
    if (node.node_type != kBodyNodeType) continue;
    const auto bound =
        openparasolid::BindBodyFaces(model, node.id, kBindingTolerance);
    if (!bound.ok()) continue;
    for (const openparasolid::FaceTrimming& face : bound.value().faces) {
      if (auto fill = ReadFace(model, face)) result.push_back(std::move(*fill));
    }
  }
  return result;
}

std::vector<AreaFill> ReadAreaFills(std::span<const uint8_t> definition) {
  std::vector<AreaFill> result;
  for (const std::span<const uint8_t> body : FindSolidHatchBodies(definition)) {
    if (const auto model = ReadModel(body)) {
      std::vector<AreaFill> fills = EvaluateAreaFills(*model);
      std::move(fills.begin(), fills.end(), std::back_inserter(result));
    }
  }
  return result;
}

std::vector<BlockPlacement> ReadBlockPlacements(
    std::span<const uint8_t> definition) {
  // 9 f64 rotation, u8 flag, 7 undefined bytes, 3 f64 translation, f64 scale
  constexpr std::size_t kLastElement = 64;
  constexpr std::size_t kTranslation = 80;
  constexpr std::size_t kBytes = 112;
  constexpr std::array<uint8_t, 8> kOne = {0, 0, 0, 0, 0, 0, 0xF0, 0x3F};
  std::vector<BlockPlacement> result;
  std::set<std::tuple<double, double, double, double, double>> seen;
  if (definition.size() < kBytes) return result;
  auto position = definition.begin() + kLastElement;
  while (true) {
    position =
        std::search(position, definition.end(), kOne.begin(), kOne.end());
    if (position == definition.end()) return result;
    const std::size_t begin =
        static_cast<std::size_t>(position - definition.begin()) - kLastElement;
    ++position;
    if (begin + kBytes > definition.size()) return result;
    if (definition[begin + kLastElement + 8] > 1) continue;
    std::array<double, 8> rotation{};
    for (std::size_t index = 0; index < rotation.size(); ++index)
      rotation[index] = ReadF64Le(definition, begin + index * 8);
    const double cosine = rotation[0];
    const double sine = rotation[1];
    const double x = ReadF64Le(definition, begin + kTranslation);
    const double y = ReadF64Le(definition, begin + kTranslation + 8);
    const double z = ReadF64Le(definition, begin + kTranslation + 16);
    const double scale = ReadF64Le(definition, begin + kTranslation + 24);
    // A drawing block only turns in the plane. This also rejects NaN.
    if (rotation[2] != 0 || rotation[5] != 0 || rotation[6] != 0 ||
        rotation[7] != 0 ||
        !(std::abs(cosine * cosine + sine * sine - 1) < 1e-9) ||
        !(std::abs(rotation[4] - cosine) < 1e-9) ||
        !(std::abs(rotation[3] + sine) < 1e-9) || !(std::abs(x) < 10) ||
        !(std::abs(y) < 10) || !(std::abs(z) < 1e-9) ||
        !(scale > 1e-3 && scale < 1e3))
      continue;
    const auto round = [](double value) { return std::round(value * 1e9); };
    if (seen.emplace(round(cosine), round(sine), round(x), round(y),
                     round(scale))
            .second)
      result.push_back({cosine, sine, scale, {x, y}});
  }
}

std::vector<FilledRegion2D> PlaceAreaFills(
    std::span<const AreaFill> fills, std::span<const BlockPlacement> placements,
    std::span<const Line2D> lines, std::span<const Arc2D> arcs) {
  std::vector<FilledRegion2D> result;
  std::vector<Vec2> ends;  // sorted by x
  for (const Line2D& line : lines) {
    ends.push_back(line.start);
    ends.push_back(line.end);
  }
  std::vector<AreaFill::Ring> circles;
  for (const Arc2D& arc : arcs) {
    ends.push_back(arc.start);
    ends.push_back(arc.end);
    if (std::hypot(arc.end.x - arc.start.x, arc.end.y - arc.start.y) <
        kMatchTolerance)
      circles.push_back({arc.center, std::hypot(arc.start.x - arc.center.x,
                                                arc.start.y - arc.center.y)});
  }
  const auto before = [](Vec2 a, Vec2 b) { return a.x < b.x; };
  std::sort(ends.begin(), ends.end(), before);
  const auto is_end = [&](Vec2 point) {
    for (auto end =
             std::lower_bound(ends.begin(), ends.end(),
                              Vec2{point.x - kMatchTolerance, 0}, before);
         end != ends.end() && end->x <= point.x + kMatchTolerance; ++end) {
      if (std::abs(end->y - point.y) <= kMatchTolerance) return true;
    }
    return false;
  };
  for (const AreaFill& fill : fills) {
    if (fill.corners.empty() && fill.rings.empty()) continue;
    for (const BlockPlacement& placement : placements) {
      const auto place = [&](Vec2 point) {
        return Vec2{placement.translation.x +
                        placement.scale * (placement.cosine * point.x -
                                           placement.sine * point.y),
                    placement.translation.y +
                        placement.scale * (placement.sine * point.x +
                                           placement.cosine * point.y)};
      };
      const bool shown =
          std::all_of(fill.corners.begin(), fill.corners.end(),
                      [&](Vec2 corner) { return is_end(place(corner)); }) &&
          std::all_of(fill.rings.begin(), fill.rings.end(),
                      [&](const AreaFill::Ring& ring) {
                        const Vec2 center = place(ring.center);
                        const double radius = ring.radius * placement.scale;
                        return std::any_of(
                            circles.begin(), circles.end(),
                            [&](const AreaFill::Ring& circle) {
                              return std::hypot(circle.center.x - center.x,
                                                circle.center.y - center.y) <=
                                         kMatchTolerance &&
                                     std::abs(circle.radius - radius) <=
                                         kMatchTolerance;
                            });
                      });
      if (!shown) continue;
      FilledRegion2D region;
      for (const std::vector<Vec2>& loop : fill.loops) {
        std::vector<Vec2>& placed = region.loops.emplace_back();
        std::transform(loop.begin(), loop.end(), std::back_inserter(placed),
                       place);
      }
      region.source_table = "Contents/Definition/skHatchData_c";
      result.push_back(std::move(region));
    }
  }
  return result;
}

}  // namespace openswx::internal
