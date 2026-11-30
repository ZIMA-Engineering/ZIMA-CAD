#pragma once
#include <zima/workspace/part_transactions.hpp>
#include <optional>

namespace zima::workspace {
// Call only after validating the effective bend parameters and confirming that
// the owned Sketch is unchanged. Tool labels/snapshots do not drive geometry;
// Ri and K are ordinary bend parameters, validated separately by the caller.
inline std::optional<bool> commit_bending_tool_metadata(Workspace& live,
        const std::string& id,const document::HistoryContainer& value) {
    auto* state=live.open_part(id);if(!state)return {};
    const auto& before=state->session.document();const auto* old=before.find_container(value.id);
    if(!old)return {};
    auto equivalent=value;
    if(value.feature_kind==document::FeatureKind::Bend)equivalent.bend.tooling=old->bend.tooling;
    else if(value.feature_kind==document::FeatureKind::LineBend)equivalent.line_bend.tooling=old->line_bend.tooling;
    else return {};
    if(equivalent!=*old)return {};
    if(value==*old)return false;
    auto next=before;*next.find_container(value.id)=value;
    commit_part_document(live,id,std::move(next),state->session.calculated_boundaries());return true;
}
}
