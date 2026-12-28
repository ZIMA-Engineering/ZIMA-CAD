// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_HIDDEN_BODIES_H_
#define OPENSWSTEP_HIDDEN_BODIES_H_

#include <cstdint>
#include <span>
#include <vector>

#include "openparasolid/model.h"

namespace openswstep::internal {
// Reads the keys of all displayed faces from the stream "Contents/DisplayLists"
// of a part, in ascending order. The result can contain other numbers, too: a
// key that is absent does not belong to a displayed face.
std::vector<uint32_t> ReadDisplayedFaces(std::span<const uint8_t> data);

// Finds the hidden ones among all solid and sheet bodies of a part. SolidWorks
// saves the meshes of the displayed bodies only. This proves something only if
// every body is displayed either completely or not at all, and at least one is
// displayed. Otherwise no body is reported as hidden.
//
// `displayed` must come from the configuration of the bodies.
std::vector<bool> FindHiddenBodies(
    const openparasolid::Model& model,
    std::span<const openparasolid::NodeId> bodies,
    std::span<const uint32_t> displayed);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_HIDDEN_BODIES_H_
