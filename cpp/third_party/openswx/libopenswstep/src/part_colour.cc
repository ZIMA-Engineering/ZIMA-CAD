// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "part_colour.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace openswstep::internal {
namespace {
// Offset behind the first definition of a class in an MFC archive: 0xFFFF, a
// schema number, the length of the name and the name.
std::optional<std::size_t> FindClass(std::span<const uint8_t> data,
                                     std::string_view name) {
  constexpr std::size_t kPrefix = 6;
  auto at = data.begin();
  while (true) {
    at = std::search(at, data.end(), name.begin(), name.end());
    if (at == data.end()) return std::nullopt;
    const auto offset = static_cast<std::size_t>(at - data.begin());
    if (offset >= kPrefix && data[offset - 6] == 0xff &&
        data[offset - 5] == 0xff && data[offset - 2] == name.size() &&
        data[offset - 1] == 0)
      return offset + name.size();
    ++at;
  }
}
}  // namespace
std::optional<openparasolid::Colour> ReadPartColour(
    std::span<const uint8_t> data) {
  const auto part = FindClass(data, "moPart_c");
  if (!part) return std::nullopt;
  // The units follow the colour of the part. Records behind them belong to
  // features and bodies.
  const auto units = FindClass(data, "moUnitsTable_c");
  if (!units || *units < *part) return std::nullopt;
  const auto header = data.subspan(*part, *units - *part);
  const auto colour = FindClass(header, "moVisualProperties_c");
  if (!colour || header.size() - *colour < 4) return std::nullopt;
  const auto rgb = header.subspan(*colour, 4);  // 0x00BBGGRR
  if (rgb[3] != 0) return std::nullopt;
  return openparasolid::Colour{rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0};
}
}  // namespace openswstep::internal
