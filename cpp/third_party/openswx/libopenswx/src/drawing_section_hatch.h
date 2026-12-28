// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

#include "openswx/drawing_geometry.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace openswx::internal {

/// The crosshatch assigned to the cut faces of one section view.
struct SectionHatch {
  uint32_t pattern_id = 0;
  double angle = 0.0;
  double scale = 1.0;
};

/// Reads the moHatchOverrideEntry_c patterns between two Definition offsets.
/// Returns nothing when the range holds no pattern, several different ones
/// (their faces are not resolved), or one that is not made of full lines.
std::optional<SectionHatch>
ReadSectionHatch(std::span<const uint8_t> definition, std::size_t begin,
                 std::size_t end);

/// Fills sheet-space triangles with the hatch. The pattern starts at `origin`,
/// the projected model origin, and is not affected by the view scale.
/// Adjacent triangles yield one continuous line.
std::vector<std::array<Vec2, 2>>
HatchTriangles(const SectionHatch &hatch, Vec2 origin,
               std::span<const std::array<Vec2, 3>> triangles);

} // namespace openswx::internal
