// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_section_edges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <utility>
#include <variant>

#include "internal/decompressor.h"
#include "openparasolid/brep.h"
#include "openparasolid/evaluate.h"
#include "openparasolid/schema.h"

namespace openswx::internal {
namespace {

/// Starts a compressed Parasolid body.
constexpr std::array<uint8_t, 16> kBodyMarker = {
    0x23, 0x1D, 0xD5, 0x71, 0xDA, 0x81, 0x48, 0xA2,
    0xA8, 0x58, 0x98, 0xB2, 0x1B, 0x89, 0xEF, 0x99};
constexpr double kBindingTolerance = 1e-8;
constexpr int kCurveSegments = 64;
constexpr uint16_t kBodyNodeType = 12;

uint32_t ReadU32Le(std::span<const uint8_t> data, std::size_t offset) {
  uint32_t value = 0;
  for (std::size_t index = 4; index-- > 0;)
    value = value << 8 | data[offset + index];
  return value;
}

Vec3 Sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

double Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

double SineBetween(Vec3 a, Vec3 b) {
  const Vec3 cross{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                   a.x * b.y - a.y * b.x};
  return std::sqrt(Dot(cross, cross) / (Dot(a, a) * Dot(b, b)));
}

double DistanceToSegment(Vec3 point, Vec3 start, Vec3 end) {
  const Vec3 along = Sub(end, start);
  const Vec3 offset = Sub(point, start);
  const double length = Dot(along, along);
  const double fraction =
      length > 0 ? std::clamp(Dot(offset, along) / length, 0.0, 1.0) : 0.0;
  const Vec3 rest{offset.x - fraction * along.x, offset.y - fraction * along.y,
                  offset.z - fraction * along.z};
  return std::sqrt(Dot(rest, rest));
}

/// The normal of the face of `fin` in the middle of the edge.
std::optional<Vec3> MiddleNormal(const openparasolid::Model& model,
                                 const openparasolid::BoundFinGeometry& fin) {
  const auto middle =
      openparasolid::EvaluateBoundFin(model, fin, 0.5, kBindingTolerance);
  if (!middle.ok()) return std::nullopt;
  const auto normal = openparasolid::EvaluateSurfaceNormal(
      model, fin.surface, middle.value().uv.u, middle.value().uv.v);
  if (!normal.ok()) return std::nullopt;
  return Vec3{normal.value().x, normal.value().y, normal.value().z};
}

struct PendingEdge {
  SectionEdge edge;
  std::optional<Vec3> normal;
};

/// Adds the edges of one face. An edge of two faces is added once.
bool AddEdges(const openparasolid::Model& model,
              const openparasolid::FaceTrimming& face,
              std::map<openparasolid::NodeId, PendingEdge>& edges) {
  constexpr double kTangentSine = 1e-3;
  for (const openparasolid::FaceTrimLoop& loop : face.loops) {
    for (const openparasolid::BoundFinGeometry& fin : loop.fins) {
      const std::optional<Vec3> normal = MiddleNormal(model, fin);
      const auto [entry, inserted] = edges.try_emplace(fin.use.edge);
      PendingEdge& pending = entry->second;
      if (!inserted) {
        pending.edge.tangent =
            normal && pending.normal &&
            SineBetween(*normal, *pending.normal) < kTangentSine;
        continue;
      }
      pending.normal = normal;
      const openparasolid::ModelNode* curve = model.FindNode(fin.curve);
      const bool straight = curve != nullptr && curve->geometry &&
                            std::holds_alternative<openparasolid::LineGeometry>(
                                model.geometry()[*curve->geometry].payload);
      const int segments = straight ? 1 : kCurveSegments;
      for (int index = 0; index <= segments; ++index) {
        const auto sample = openparasolid::EvaluateBoundFin(
            model, fin, static_cast<double>(index) / segments,
            kBindingTolerance);
        if (!sample.ok()) return false;
        const auto& position = sample.value().curve.position;
        pending.edge.points.push_back({position.x, position.y, position.z});
      }
    }
  }
  return true;
}

}  // namespace

bool IsHatchOnly(std::span<const Line3D> lines, Vec3 direction) {
  constexpr double kParallelSine = 1e-6;
  constexpr double kPlaneTolerance = 1e-7;
  if (lines.size() < 2) return false;
  const Vec3 first = Sub(lines[0].end, lines[0].start);
  return std::all_of(lines.begin(), lines.end(), [&](const Line3D& line) {
    const Vec3 along = Sub(line.end, line.start);
    return SineBetween(first, along) < kParallelSine &&
           std::abs(Dot(Sub(line.start, lines[0].start), direction)) <
               kPlaneTolerance &&
           std::abs(Dot(Sub(line.end, lines[0].start), direction)) <
               kPlaneTolerance;
  });
}

std::optional<std::vector<SectionEdge>> EvaluateSectionEdges(
    const openparasolid::Model& model) {
  std::vector<SectionEdge> result;
  for (const openparasolid::ModelNode& node : model.nodes()) {
    if (node.node_type != kBodyNodeType) continue;
    const auto bound =
        openparasolid::BindBodyFaces(model, node.id, kBindingTolerance);
    if (!bound.ok()) return std::nullopt;
    std::map<openparasolid::NodeId, PendingEdge> edges;
    for (const openparasolid::FaceTrimming& face : bound.value().faces) {
      if (!AddEdges(model, face, edges)) return std::nullopt;
    }
    for (auto& [id, pending] : edges) result.push_back(std::move(pending.edge));
  }
  if (result.empty()) return std::nullopt;
  return result;
}

std::optional<std::vector<std::span<const uint8_t>>> FindSectionBodies(
    std::span<const uint8_t> stream) {
  // u32 1, u32 count of the bodies, then for each one some bytes and
  //   u32 size + 5, u8 0, u32 size, body
  constexpr std::size_t kHeader = 8;
  constexpr std::size_t kPrefix = 9;
  if (stream.size() < kHeader) return std::nullopt;
  std::vector<std::span<const uint8_t>> result;
  auto position = stream.begin() + kHeader;
  while (true) {
    position = std::search(position, stream.end(), kBodyMarker.begin(),
                           kBodyMarker.end());
    if (position == stream.end()) break;
    const auto body = static_cast<std::size_t>(position - stream.begin());
    if (body < kHeader + kPrefix) return std::nullopt;
    const uint32_t size = ReadU32Le(stream, body - 4);
    if (size < kBodyMarker.size() || size > stream.size() - body ||
        stream[body - 5] != 0 || ReadU32Le(stream, body - kPrefix) != size + 5)
      return std::nullopt;
    result.push_back(stream.subspan(body, size));
    position += static_cast<std::ptrdiff_t>(size);
  }
  if (result.empty() || result.size() != ReadU32Le(stream, 4))
    return std::nullopt;
  return result;
}

std::optional<std::vector<SectionEdge>> ReadSectionEdges(
    std::span<const uint8_t> stream) {
  const auto bodies = FindSectionBodies(stream);
  if (!bodies) return std::nullopt;
  std::vector<SectionEdge> result;
  for (const std::span<const uint8_t> body : *bodies) {
    const auto data = InflateZlb(body);
    if (!data) return std::nullopt;
    const auto parsed = openparasolid::SchemaParser::Parse(*data);
    if (!parsed.ok() || !parsed.value().complete) return std::nullopt;
    const auto model = openparasolid::ModelBuilder::Build(parsed.value());
    if (!model.ok()) return std::nullopt;
    auto edges = EvaluateSectionEdges(model.value());
    if (!edges) return std::nullopt;
    std::move(edges->begin(), edges->end(), std::back_inserter(result));
  }
  return result;
}

bool BoundsHatch(std::span<const SectionEdge> edges,
                 std::span<const Line3D> hatch) {
  // Curves are compared with their chords.
  constexpr double kDistance = 5e-6;
  const auto on_edge = [&](Vec3 point) {
    return std::any_of(
        edges.begin(), edges.end(), [&](const SectionEdge& edge) {
          for (std::size_t index = 1; index < edge.points.size(); ++index) {
            if (DistanceToSegment(point, edge.points[index - 1],
                                  edge.points[index]) <= kDistance)
              return true;
          }
          return false;
        });
  };
  return !hatch.empty() &&
         std::all_of(hatch.begin(), hatch.end(), [&](const Line3D& line) {
           return on_edge(line.start) && on_edge(line.end);
         });
}

}  // namespace openswx::internal
