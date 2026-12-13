#pragma once
#include <zima/workspace/imported_feature_operations.hpp>
#include <set>

namespace zima::workspace {
[[nodiscard]] bool delete_imported_faces(Workspace&, const kernel::OcctKernel&,
    const std::string& document, const std::string& container, const std::set<std::string>& keys);
}
