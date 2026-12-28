// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

/// @file third_party_editor.h
/// @brief Reads and changes the data of add-ins in modern SolidWorks files.
///
/// SolidWorks offers two kinds of storage to add-ins:
/// - A single stream (`Get3rdPartyStorage`) is stored in the file as
///   `ThirdPty/<name>`. Use ContainerEditor::ReadStream(),
///   ContainerEditor::SetStream() and ContainerEditor::RemoveStream(). These
///   names are case-sensitive.
/// - A store with several streams and nested storages
///   (`Get3rdPartyStorageStore`) is accessed with the functions below.

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "openswx/container_editor.h"
#include "openswx/document.h"

namespace openswx {

/// @brief Contents of a third-party store.
///
/// Maps paths such as `Settings/colors` to the bytes of the stream. A key that
/// ends with `/` stands for a storage without contents.
using ThirdPartyStore = std::map<std::string, std::vector<uint8_t>>;

/// @brief Returns the names of all third-party stores.
[[nodiscard]] Result<std::vector<std::string>> ReadThirdPartyStoreNames(
    const ContainerEditor& editor);

/// @brief Returns the contents of a third-party store.
///
/// Names are compared without regard to case (ASCII and Latin-1 letters).
/// Fails if the store does not exist.
[[nodiscard]] Result<ThirdPartyStore> ReadThirdPartyStore(
    const ContainerEditor& editor, std::string_view name);

/// @brief Creates a third-party store or replaces its complete contents.
///
/// Each part of a path has 1 to 31 characters from ASCII and Latin-1, except
/// `/`, `\`, `:`, `!` and U+00FF. Names that differ only in case are the same.
/// Other stores are kept.
///
/// Fails without changes if a name is invalid or used twice, or if the existing
/// stores are damaged.
/// @return true if an existing store was replaced, false if it was added.
[[nodiscard]] Result<bool> SetThirdPartyStore(ContainerEditor& editor,
                                              std::string_view name,
                                              const ThirdPartyStore& contents);

/// @brief Removes a third-party store with its contents.
/// @return false if it does not exist.
[[nodiscard]] Result<bool> RemoveThirdPartyStore(ContainerEditor& editor,
                                                 std::string_view name);

}  // namespace openswx
