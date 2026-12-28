// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_ASSEMBLY_BODIES_H_
#define OPENSWSTEP_ASSEMBLY_BODIES_H_

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace openswstep::internal {
// A body that a feature of an assembly has changed, for example with a hole
// through several parts. The part file keeps the unchanged body.
struct ChangedBody {
  // Component names from the assembly down to the part.
  std::vector<std::string> component;
  // Stream of the assembly file below "Attachments/" with the changed body.
  // Several changed bodies of a component can share a stream.
  std::string stream;
};
// Reads the stream "Contents/Config-N-Attachment" of an assembly. Returns
// nothing unless the complete stream has the known layout.
std::optional<std::vector<ChangedBody>> ReadChangedBodies(
    std::span<const uint8_t> data);
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_ASSEMBLY_BODIES_H_
