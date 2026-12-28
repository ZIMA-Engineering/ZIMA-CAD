// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// drawing_area_fill.h — solid fills of sketches and blocks, such as logos.

#include <cstdint>
#include <span>
#include <vector>

#include "openparasolid/model.h"
#include "openswx/drawing_geometry.h"

namespace openswx::internal {

/// A solid fill in the coordinates of its sketch or block. The boundary is
/// evaluated from the stored planar face.
struct AreaFill {
  struct Ring {
    Vec2 center;
    double radius = 0;
  };
  /// Closed polylines, without a repeated first point.
  std::vector<std::vector<Vec2>> loops;
  /// The vertices of the face and its full circles. They identify the place on
  /// the sheet.
  std::vector<Vec2> corners;
  std::vector<Ring> rings;
};

/// A rotation, then a scale, then a translation.
struct BlockPlacement {
  double cosine = 1;
  double sine = 0;
  double scale = 1;
  Vec2 translation;
};

/// Finds the compressed bodies of the area hatches of the type "solid".
[[nodiscard]] std::vector<std::span<const uint8_t>> FindSolidHatchBodies(
    std::span<const uint8_t> definition);

/// Evaluates the faces of all bodies. Faces outside of the plane z = 0 and
/// unsupported ones are left out.
[[nodiscard]] std::vector<AreaFill> EvaluateAreaFills(
    const openparasolid::Model& model);

/// Reads the solid area hatches. Damaged and unsupported ones are left out.
[[nodiscard]] std::vector<AreaFill> ReadAreaFills(
    std::span<const uint8_t> definition);

/// Finds the placements of block instances. The result can contain matrices of
/// other objects, but does not contain a placement twice.
[[nodiscard]] std::vector<BlockPlacement> ReadBlockPlacements(
    std::span<const uint8_t> definition);

/// Places the fills on the sheet. The Definition does not tell which instances
/// are shown on the sheet, so a fill is only placed where all its corners and
/// circles coincide with visible cached lines and arcs.
[[nodiscard]] std::vector<FilledRegion2D> PlaceAreaFills(
    std::span<const AreaFill> fills, std::span<const BlockPlacement> placements,
    std::span<const Line2D> lines, std::span<const Arc2D> arcs);

}  // namespace openswx::internal
