// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_face_edges.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

namespace openswx::internal {
namespace {

constexpr uint8_t kVisibleEdge = 0x21;

using PointKey = std::array<int64_t, 3>;
using EdgeKey = std::pair<PointKey, PointKey>;

// The meshes of two faces have the same points at their common border.
PointKey KeyOf(Vec3 point) {
  constexpr double kToleranceM = 1e-7;
  return {static_cast<int64_t>(std::llround(point.x / kToleranceM)),
          static_cast<int64_t>(std::llround(point.y / kToleranceM)),
          static_cast<int64_t>(std::llround(point.z / kToleranceM))};
}

struct MeshEdge {
  Vec3 start;
  Vec3 end;
  int triangles = 0;
  int facing = 0;  // triangles that face the observer
};

// How much a triangle faces the observer, as the cosine of the angle.
double Facing(Vec3 a, Vec3 b, Vec3 c, Vec3 to_observer) {
  const Vec3 u{b.x - a.x, b.y - a.y, b.z - a.z};
  const Vec3 v{c.x - a.x, c.y - a.y, c.z - a.z};
  const Vec3 normal{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z,
                    u.x * v.y - u.y * v.x};
  const double length = std::hypot(normal.x, normal.y, normal.z);
  if (!(length > 0.0)) return 0.0;
  return (normal.x * to_observer.x + normal.y * to_observer.y +
          normal.z * to_observer.z) /
         length;
}

}  // namespace

std::vector<Line3D> FindFaceEdges(std::span<const FaceTessellation> faces,
                                  Vec3 to_observer) {
  std::vector<Line3D> lines;
  std::map<EdgeKey, bool> drawn;
  for (const FaceTessellation& face : faces) {
    std::map<EdgeKey, MeshEdge> edges;
    for (const std::array<uint32_t, 3>& triangle : face.triangles) {
      if (triangle[0] >= face.vertices.size() ||
          triangle[1] >= face.vertices.size() ||
          triangle[2] >= face.vertices.size()) {
        continue;
      }
      const std::array<Vec3, 3> points = {face.vertices[triangle[0]],
                                          face.vertices[triangle[1]],
                                          face.vertices[triangle[2]]};
      const std::array<PointKey, 3> keys = {KeyOf(points[0]), KeyOf(points[1]),
                                            KeyOf(points[2])};
      if (keys[0] == keys[1] || keys[1] == keys[2] || keys[2] == keys[0]) {
        continue;
      }
      const double facing =
          Facing(points[0], points[1], points[2], to_observer);
      for (std::size_t i = 0; i < 3; ++i) {
        const std::size_t j = (i + 1) % 3;
        const EdgeKey key = keys[i] < keys[j] ? EdgeKey{keys[i], keys[j]}
                                              : EdgeKey{keys[j], keys[i]};
        MeshEdge& edge = edges[key];
        edge.start = points[i];
        edge.end = points[j];
        ++edge.triangles;
        if (facing > 0.0) ++edge.facing;
      }
    }
    for (const auto& [key, edge] : edges) {
      const bool border = edge.triangles == 1;
      const bool silhouette = edge.triangles == 2 && edge.facing == 1;
      if (!border && !silhouette) continue;
      if (!drawn.emplace(key, true).second) continue;
      lines.push_back({edge.start, edge.end, face.source_offset, kVisibleEdge});
    }
  }
  return lines;
}

}  // namespace openswx::internal
