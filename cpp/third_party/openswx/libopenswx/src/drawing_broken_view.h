// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// drawing_broken_view.h — the pieces of broken views.
//
// A broken view leaves out parts of the model between pairs of break lines
// (moBreakLine_c in Contents/Definition) and moves the pieces together.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "openswx/drawing_geometry.h"

namespace openswx::internal {

/// A part of the view between two breaks.
struct ViewPiece {
  /// On the sheet, after the move.
  Rect2 bounds;
  /// Moves a point of the unbroken view to its place on the sheet.
  Vec2 shift;
};

struct BrokenView {
  /// The clip rectangle of the view without breaks.
  Rect2 whole;
  std::vector<ViewPiece> pieces;
};

/// Reads the breaks of a view from its object, which starts at
/// `placement.name_offset`. Returns nullopt if the view has no breaks or if
/// they do not explain the size of its clip rectangle exactly.
[[nodiscard]] std::optional<BrokenView> ReadBrokenView(
    std::span<const uint8_t> definition, const DrawingViewPlacement& placement);

}  // namespace openswx::internal
