// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/workspace/model_calculation.hpp>
namespace zima::workspace {
struct CatalogueSelection {
    std::string source_id, row_id;
    std::map<std::string,std::string> inputs;
};
// The caller owns an empty private staging directory. Publish it only after
// this operation succeeds. No file in the source tree is ever a save target.
void stage_catalogue_copy(Workspace sources,const kernel::OcctKernel&,
    const std::filesystem::path& source,const CatalogueSelection&,
    const std::filesystem::path& target);
}
