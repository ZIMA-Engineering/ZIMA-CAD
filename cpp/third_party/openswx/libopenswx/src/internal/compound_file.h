// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/compound_file.h — Lossless reader and writer for OLE2 compound files
// embedded in modern SolidWorks files.
//
// Unlike ole2_parser.h, which reads as much as possible from legacy documents,
// this reader rejects damaged files, so that rewriting them loses nothing.
// See Microsoft [MS-CFB] for format details.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace openswx::internal {

struct CompoundEntry {
  std::u16string name;  // empty for the root
  bool is_storage{};
  std::array<uint8_t, 16> class_id{};
  std::array<uint8_t, 4> state_bits{};
  std::array<uint8_t, 16> times{};      // creation and modification
  std::vector<uint8_t> data;            // of a stream
  std::vector<CompoundEntry> children;  // of a storage, in directory order
};

// Returns the root storage, or std::nullopt if the file is damaged.
[[nodiscard]] std::optional<CompoundEntry> ReadCompoundFile(
    std::span<const uint8_t> data);

// Writes a file with sectors of 512 bytes. Children must be in directory order.
// Returns std::nullopt if the file would exceed 2 GiB.
[[nodiscard]] std::optional<std::vector<uint8_t>> WriteCompoundFile(
    const CompoundEntry& root);

// Compares two names in directory order: by length, then by upper-case code
// units. Only the case of ASCII and Latin-1 letters is known. Returns a
// negative value, zero or a positive value.
[[nodiscard]] int CompareCompoundNames(std::u16string_view a,
                                       std::u16string_view b);

}  // namespace openswx::internal
