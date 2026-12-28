// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "openswx/drawing_geometry.h"

namespace openswx::internal {

/// The rectangle of a picture in sheet metres.
struct PictureFrame {
  Vec2 bottom_left;
  double width = 0;
  double height = 0;
};

/// Reads an uncompressed device-independent bitmap: header, palette and rows
/// of 4n bytes. `pixel_offset` is 0 if the rows follow the palette. The
/// placement of the image is not set.
std::optional<RasterImage2D> ReadBitmap(std::span<const uint8_t> data,
                                        std::size_t pixel_offset);

/// Draws a Windows metafile without its placeable header into `frame`. Returns
/// nothing if it has a record whose effect is not supported.
/// See Microsoft [MS-WMF] for format details.
std::optional<std::vector<DrawingEntity>> ReadMetafile(
    std::span<const uint8_t> data, const PictureFrame& frame,
    const std::string& source);

}  // namespace openswx::internal
