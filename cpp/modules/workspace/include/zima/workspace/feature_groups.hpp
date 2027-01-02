#pragma once
#include <string>
#include <vector>

namespace zima::workspace {
class Workspace;
void group_features(Workspace&,const std::string& owner,const std::vector<std::string>& members);
void ungroup_features(Workspace&,const std::string& owner,const std::string& group);
}
