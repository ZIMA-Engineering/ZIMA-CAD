#pragma once
#include <zima/workspace/workspace.hpp>
namespace zima::workspace {
// Explicit regeneration/changed Feature OK; no tab activation or scene rebuild.
bool refresh_linked_sketch_profiles(const Workspace&,document::PartDocument&,const std::string& only_feature = {});
bool refresh_linked_sketch_profiles(const Workspace&,assembly::AssemblyDocument&,const std::string& only_feature = {});
}
