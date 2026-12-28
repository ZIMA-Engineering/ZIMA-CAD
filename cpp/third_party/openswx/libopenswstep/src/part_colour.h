// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_PART_COLOUR_H_
#define OPENSWSTEP_PART_COLOUR_H_

#include <cstdint>
#include <optional>
#include <span>

#include "openparasolid/model.h"

namespace openswstep::internal {
// Reads the colour of a part from its stream "Contents/Config-N". It applies to
// everything without a colour of its own. Returns nothing unless the record is
// at its known place.
std::optional<openparasolid::Colour> ReadPartColour(
    std::span<const uint8_t> data);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_PART_COLOUR_H_
