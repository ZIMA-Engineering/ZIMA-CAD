#pragma once
#include <zima/document/part_document.hpp>
#include <algorithm>
#include <optional>
#include <set>

namespace zima::document {
// Deferred definitions remain in the live history. Reference inspection must
// use the same authored boundary as calculation, never validate the suffix
// against a prefix's incomplete geometry or diagnose its retained frames.
inline std::set<std::string> history_cursor_deferred_objects(const PartDocument& source) {
    std::set<std::string> result;
    if(source.body_history.bodies().empty()) {
        for(std::size_t i=source.effective_history_cursor();i<source.history_order.size();++i)
            result.insert(source.history_order[i].id);
    } else for(const auto& body:source.body_history.bodies())
        for(std::size_t i=body.cursor;i<body.entries.size();++i)
            result.insert(body.entries[i].id);
    return result;
}

// A disposable definition view for reference indexing/inspection. Using this
// view for material calculation additionally requires the workspace's scoped
// publication capability check (global analyses and compound ownership).
inline std::optional<PartDocument> history_cursor_reference_document(const PartDocument& source) {
    const auto deferred=history_cursor_deferred_objects(source);
    if(deferred.empty())return std::nullopt;
    auto result=source;
    std::erase_if(result.history,[&](const auto& feature){return deferred.contains(feature.id);});
    std::erase_if(result.sketches,[&](const auto& sketch) {
        return deferred.contains(sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id);
    });
    std::erase_if(result.constructions,[&](const auto& object){return deferred.contains(object.id);});
    std::erase_if(result.reference_errors,[&](const auto& error){return deferred.contains(error.first);});
    if(source.body_history.bodies().empty()) {
        result.history_order.resize(source.effective_history_cursor());
    } else {
        auto graph=result.body_history;
        for(auto body:source.body_history.bodies()) {
            body.entries.resize(body.cursor);
            graph.update_body(std::move(body));
        }
        result.set_body_history(std::move(graph));
    }
    return result;
}
}
