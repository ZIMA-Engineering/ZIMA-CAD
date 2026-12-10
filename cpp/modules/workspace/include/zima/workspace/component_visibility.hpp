#pragma once
#include <zima/workspace/workspace.hpp>
#include <algorithm>

namespace zima::workspace {
// Visibility belongs to the immediate owning Assembly. One presentation-only
// transaction restores its components; suppression, mates and source data stay
// untouched. Repeating the action is a no-op, including for Undo history.
inline bool show_all_components(Workspace& live, const std::string& document_id) {
    auto* state=live.open_assembly(document_id);
    if(!state)throw std::invalid_argument("Component commands require an open Assembly.");
    if(std::ranges::all_of(state->session.document().components,
            [](const auto& component){return component.visible;}))return false;
    auto next=state->session.document();
    for(auto& component:next.components)component.visible=true;
    state->session.commit(std::move(next));
    return true;
}
}
