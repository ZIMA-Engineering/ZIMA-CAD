// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/workspace/workspace.hpp>
#include <functional>
#include <map>

namespace zima::workspace::detail {
struct PublishedSource { std::filesystem::path file;std::string id; };
using CatalogueFiles=std::map<std::string,PublishedSource>;
using CatalogueTarget=std::function<std::filesystem::path(const Workspace&,const std::filesystem::path&,const std::string&)>;
// The caller owns a private staging directory. Its layout must survive publication.
CatalogueFiles stage_local_tree(Workspace,const std::filesystem::path&,const std::string&,const CatalogueTarget&);
}
