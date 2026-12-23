#pragma once

#include <zima/workspace/workspace.hpp>

namespace zima::app::workspace_detail {

// A Part member may carry a copy of the table for evaluation. Only the
// generic Part should expose its editor, including the read-only viewer.
inline bool is_part_family_member(const workspace::Workspace& workspace,const std::string& id) {
    const auto* part=workspace.open_part(id);
    return part&&!part->session.document().family.parent_id.empty();
}

} // namespace zima::app::workspace_detail
