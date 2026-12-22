#pragma once

#include <zima/document/part_document.hpp>
#include <nlohmann/json_fwd.hpp>

namespace zima::document {

// A history row and a calculated Body boundary have different indices.
// Group parents and Sketches occupy rows but publish no boundary.
inline bool publishes_body_operation(const HistoryContainer* feature) {
    return feature && feature->feature_kind != FeatureKind::Sketch &&
        feature->feature_kind != FeatureKind::SheetProfile &&
        !is_mechanics_compound(feature->feature_kind);
}

namespace part_history {
[[nodiscard]] PartHistoryEntry read_entry(const nlohmann::json& entry);
void restore_order(PartDocument& part, const nlohmann::json& root);
[[nodiscard]] nlohmann::json serialize_order(const PartDocument& part);
}  // namespace part_history
}  // namespace zima::document
