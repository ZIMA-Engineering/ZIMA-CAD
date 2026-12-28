// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// drawing_section_edges.h — edges of the cut bodies of section views.
//
// The edge cache of some shaded section views contains only the hatch. Their
// edges are those of the cut body in SectionBodies/View-N.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "openparasolid/model.h"
#include "openswx/drawing_geometry.h"

namespace openswx::internal {

/// One edge as a polyline in the coordinates of the model.
struct SectionEdge {
  std::vector<Vec3> points;
  /// Both faces have the same tangent plane.
  bool tangent = false;
};

/// Tells whether the lines can only be a hatch: at least two parallel ones in
/// one plane across the direction of the view.
[[nodiscard]] bool IsHatchOnly(std::span<const Line3D> lines, Vec3 direction);

/// Finds the compressed bodies of a SectionBodies/View-N stream. Returns
/// nullopt if it is damaged or contains fewer bodies than it tells.
[[nodiscard]] std::optional<std::vector<std::span<const uint8_t>>>
FindSectionBodies(std::span<const uint8_t> stream);

/// Evaluates the edges of all bodies. Returns nullopt if one is unsupported.
[[nodiscard]] std::optional<std::vector<SectionEdge>> EvaluateSectionEdges(
    const openparasolid::Model& model);

/// Reads a SectionBodies/View-N stream. Returns nullopt if a body is missing,
/// damaged or unsupported, so that a result is always complete.
[[nodiscard]] std::optional<std::vector<SectionEdge>> ReadSectionEdges(
    std::span<const uint8_t> stream);

/// Tells whether every line of the hatch starts and ends on an edge. The name
/// of the stream does not tell which view it belongs to, but this does.
[[nodiscard]] bool BoundsHatch(std::span<const SectionEdge> edges,
                               std::span<const Line3D> hatch);

}  // namespace openswx::internal
