#pragma once
#include <zima/workspace/workspace.hpp>

namespace zima::workspace {
// Metadata only; a failed preparation participates in shared second-OK
// confirmation. Incomplete native structures cannot be acknowledged.
[[nodiscard]] bool commit_flexibility(Workspace&,const std::string& document,
    document::BodyFlexibilityDefinition);
// Explicit regeneration validates against the newly calculated native source.
// Failure retains identity and the last valid frame for repair.
void refresh_flexibility_definitions(document::PartDocument&,
    const std::vector<kernel::BodyResult>&);
}
