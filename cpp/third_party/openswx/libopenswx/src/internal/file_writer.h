// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/file_writer.h — Replaces files without leaving partial results.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace openswx::internal {

// Writes data to a temporary file next to path and renames it to path. An
// existing file keeps its permissions, and a symbolic link its target path.
// Returns an error message on failure; path is unchanged in that case.
[[nodiscard]] std::optional<std::string> ReplaceFile(
    const std::filesystem::path& path, std::span<const uint8_t> data);

}  // namespace openswx::internal
