#pragma once
#include <zima/workspace/part_transactions.hpp>
#include <optional>

namespace zima::workspace {
// Call only after validating the effective bend parameters and confirming that
// the owned Sketch is unchanged. Labels may reuse geometry, but a stored
// deduction is a material-development input and must invalidate calculation.
inline std::optional<bool> commit_bending_tool_metadata(Workspace& live,
        const std::string& id,const document::HistoryContainer& value) {
    auto* state=live.open_part(id);if(!state)return {};
    const auto& before=state->session.document();const auto* old=before.find_container(value.id);
    if(!old)return {};
    const auto deduction=[](const std::optional<document::BendingToolRecord>& tool)->std::optional<double> {
        if(tool&&tool->allowance_method==document::BendAllowanceMethod::Deduction90)return tool->deduction90_mm;
        return {};
    };
    auto equivalent=value;
    if(value.feature_kind==document::FeatureKind::Bend) {
        if(deduction(value.bend.tooling)!=deduction(old->bend.tooling))return {};
        equivalent.bend.tooling=old->bend.tooling;
    } else if(value.feature_kind==document::FeatureKind::LineBend) {
        if(deduction(value.line_bend.tooling)!=deduction(old->line_bend.tooling))return {};
        equivalent.line_bend.tooling=old->line_bend.tooling;
    }
    else return {};
    if(equivalent!=*old)return {};
    if(value==*old)return false;
    auto next=before;*next.find_container(value.id)=value;
    commit_part_document(live,id,std::move(next),state->session.calculated_boundaries());return true;
}
}
