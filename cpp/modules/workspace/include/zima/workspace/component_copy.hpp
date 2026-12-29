// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/workspace/workspace.hpp>

namespace zima::workspace {
// Save As and Insert Component can read a protected source, but only create a new
// independent Part in a writable location. Never publish related drawings.
void copy_catalogue_model(const Workspace& live,const std::string& id,const std::filesystem::path& target);
void copy_component_part(const Workspace& live,const std::string& id,const std::filesystem::path& target);
}
