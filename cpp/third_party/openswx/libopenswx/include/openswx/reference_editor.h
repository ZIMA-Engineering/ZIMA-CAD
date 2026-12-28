// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

/// @file reference_editor.h
/// @brief Changes the paths of referenced documents in modern SolidWorks files.

#include <string>
#include <string_view>
#include <vector>

#include "openswx/container_editor.h"
#include "openswx/document.h"

namespace openswx {

/// @brief Returns the paths of parts and assemblies in the header of the file.
///
/// SolidWorks uses these paths to find the directly referenced documents of an
/// assembly or drawing. They can differ from Component::path, which it updates
/// at other times. The list also contains earlier references and, in
/// assemblies, the path of the document itself.
[[nodiscard]] Result<std::vector<std::string>> ReadReferences(
    const ContainerEditor& editor);

/// @brief Replaces the path of a referenced part or assembly.
///
/// @p old_path is compared with ReadReferences() without regard to case (ASCII
/// and Latin-1 letters). Without an exact match, a reference with the same file
/// name is used if there is only one. @p new_path is an absolute Windows path
/// of at most 254 characters with the same extension.
///
/// Like Document Manager, this changes the header and records the replacement
/// for SolidWorks, which updates the model data when it opens the file. The
/// paths read by SwxDocument are updated as well. Names of components keep the
/// old file name until then.
///
/// The new file is not checked. It should be a renamed, moved or edited version
/// of the old one; otherwise SolidWorks may lose mates and dimensions.
/// References of components in subassemblies are stored in the files of the
/// subassemblies.
///
/// Fails without changes if a path is invalid, if several references have the
/// file name, or if the file has an unexpected structure.
/// @return false if the document has no such reference.
[[nodiscard]] Result<bool> ReplaceReference(ContainerEditor& editor,
                                            std::string_view old_path,
                                            std::string_view new_path);

}  // namespace openswx
