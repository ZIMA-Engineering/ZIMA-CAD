// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "openswx/drawing_geometry.h"

namespace openswx::internal {

struct StoredMaterial {
  DrawingMaterial material;
  std::size_t end = 0;
};

/// Reads a moVisualProperties_c object behind its class tag up to the values
/// that describe how it reflects light.
[[nodiscard]] std::optional<StoredMaterial> ReadMaterial(
    std::span<const uint8_t> data, std::size_t offset);

}  // namespace openswx::internal
