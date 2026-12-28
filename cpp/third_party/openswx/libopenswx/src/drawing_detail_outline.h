// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// drawing_detail_outline.h — outlines of detail and cropped views.
//
// The clip rectangle of such a view is larger than its outline, but ends where
// the model does. The outline is a moDetailCircle_c in Contents/Definition: a
// circle or a sketched rectangle.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "openswx/drawing_geometry.h"

namespace openswx::internal {

/// An outline in the scale of the model, relative to the center of the view.
struct DetailOutline {
  bool round = false;
  Vec2 center;
  double half_width = 0.0;
  double half_height = 0.0;
  /// The detail view ends at the outline, but does not show it.
  bool hidden = false;
};

/// Reads the circles whose center and the rectangles whose corners are in the
/// sketch.
/// Leaves out all others.
[[nodiscard]] std::vector<DetailOutline> ReadDetailOutlines(
    std::span<const uint8_t> definition);

/// Limits the clip rectangle of a view to its outline. This is the one whose
/// margin contains the rectangle and nearly ends with it on at least one side.
/// Returns it, or does nothing if there is none or more than one.
std::optional<DetailOutline> ClipToOutline(
    std::span<const DetailOutline> outlines, DrawingViewPlacement& placement);

/// Returns the style of the outline of `detail` in the view `parent` that it
/// enlarges, or nothing if `drawn` does not contain the outline there.
[[nodiscard]] std::optional<LineStyle> FindOutlineStyle(
    std::span<const DrawingEntity> drawn, const DrawingViewPlacement& detail,
    const DrawingViewPlacement& parent);

/// Returns the pieces of the outline of a detail view that are above the model.
/// SolidWorks draws the outline only there. `faces` have the coordinates of the
/// model, `placement` comes from ClipToOutline().
[[nodiscard]] std::vector<DrawingEntity> DrawOutline(
    const DrawingViewPlacement& placement,
    std::span<const FaceTessellation> faces, const LineStyle& style);

}  // namespace openswx::internal
