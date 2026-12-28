// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "hidden_bodies.h"

#include <algorithm>
#include <cstddef>

#include "openparasolid/brep.h"

namespace openswstep::internal {
namespace {
constexpr uint32_t kNoKey = 0xffffffff;

bool IsKey(uint32_t value) { return value != 0 && value != kNoKey; }
}  // namespace

std::vector<uint32_t> ReadDisplayedFaces(std::span<const uint8_t> data) {
  // The record behind each mesh has two flags, the key and two more flags, all
  // with 32 bits. Records are not aligned.
  constexpr std::size_t kKey = 8, kSize = 20;
  const auto number = [&](std::size_t at) {
    return uint32_t{data[at]} | uint32_t{data[at + 1]} << 8 |
           uint32_t{data[at + 2]} << 16 | uint32_t{data[at + 3]} << 24;
  };
  std::vector<uint32_t> keys;
  for (std::size_t at = 0; at + kSize <= data.size(); ++at) {
    if (number(at) > 1 || number(at + 4) > 1 || number(at + kKey + 4) > 1 ||
        number(at + kKey + 8) > 1)
      continue;
    if (const auto key = number(at + kKey); IsKey(key)) keys.push_back(key);
  }
  std::sort(keys.begin(), keys.end());
  keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
  return keys;
}

std::vector<bool> FindHiddenBodies(
    const openparasolid::Model& model,
    std::span<const openparasolid::NodeId> bodies,
    std::span<const uint32_t> displayed) {
  const std::vector<bool> unknown(bodies.size());
  if (displayed.empty()) return unknown;
  std::vector<bool> hidden;
  for (const auto body : bodies) {
    const auto topology = openparasolid::ValidateBodyTopology(model, body);
    if (!topology.ok()) return unknown;
    std::size_t faces = 0, found = 0;
    for (const auto& region : topology.value().boundary.regions)
      for (const auto& shell : region.shells)
        for (const auto& face : shell.faces) {
          const auto* node = model.FindNode(face.face);
          if (!node || !node->display_key || !IsKey(*node->display_key))
            return unknown;
          ++faces;
          if (std::binary_search(displayed.begin(), displayed.end(),
                                 *node->display_key))
            ++found;
        }
    if (faces == 0 || (found != 0 && found != faces)) return unknown;
    hidden.push_back(found == 0);
  }
  if (std::find(hidden.begin(), hidden.end(), false) == hidden.end())
    return unknown;
  return hidden;
}
}  // namespace openswstep::internal
