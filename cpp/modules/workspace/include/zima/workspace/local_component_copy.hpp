// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/workspace/workspace.hpp>
#include <functional>

namespace zima::workspace {
struct LocalCopyTarget {
    assembly::InstancePath path;
    std::string owner, source_id;
    std::filesystem::path directory, file;
    bool operator==(const LocalCopyTarget&) const = default;
};
// A shorter path offers the first linked subassembly instead of its child.
// This menu query only walks open owners and never loads a closed document.
[[nodiscard]] std::optional<LocalCopyTarget> local_copy_target(const Workspace&,
    const assembly::InstancePath& selected,const std::filesystem::path& working_directory);

// Only an immediate component of the active local owner may be copied.
// New files survive Undo so Redo and other documents can still resolve them.
[[nodiscard]] std::filesystem::path copy_and_relink_component(Workspace&,
    const LocalCopyTarget&,const std::filesystem::path& working_directory,
    const std::function<void(std::function<void()>)>& runner={});
}
