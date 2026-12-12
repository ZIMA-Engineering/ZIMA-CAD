#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/document_session.hpp>
#include <algorithm>
#include <optional>
#include <set>

namespace zima::workspace {
// A private calculation document omits deferred definitions. The live document
// keeps their identities and last valid frames, so rollback is not deletion.
inline bool supports_history_cursor_calculation(
        const document::PartDocument& source) {
    if(source.body_history.bodies().size()!=1||!source.body_history.booleans().empty()||
            !source.constructions.empty()||!source.body_properties.empty()||
            !source.removed_reference_states.empty()||!source.relations.empty()||
            !source.sections.empty()||!source.measurements.empty()||
            !source.flexibility.empty())return false;
    // Global relation outputs, sections and analysis definitions need their own
    // scoped publication. Preserve their established complete-document path
    // until those contracts can be projected and verified together.
    const auto* active=&source.body_history.bodies().front();
    if(active->kind()!=document::BodyKind::Material||active->derived_copy||
            active->link||active->scale)return false;
    // Generated sheet/compound ownership must be projected as a complete branch;
    // those histories retain their established path until that projection exists.
    if(std::ranges::any_of(source.history,[](const auto& feature) {
        return feature.feature_kind==document::FeatureKind::SheetFromBody||
            feature.feature_kind==document::FeatureKind::SheetProfile||
            document::is_mechanics_compound(feature.feature_kind);
    }))return false;
    return true;
}

inline std::optional<document::PartDocument> history_cursor_calculation_document(
        const document::PartDocument& source) {
    if(!supports_history_cursor_calculation(source))return std::nullopt;
    const auto* active=&source.body_history.bodies().front();
    if(active->cursor>=active->entries.size())return std::nullopt;
    auto result=source;
    auto body=*active;
    body.entries.resize(body.cursor);
    std::set<std::string> owners;
    for(const auto& entry:body.entries)owners.insert(entry.id);
    std::erase_if(result.history,[&](const auto& feature){return !owners.contains(feature.id);});
    std::erase_if(result.sketches,[&](const auto& sketch) {
        return !owners.contains(sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id);
    });
    std::erase_if(result.reference_errors,[&](const auto& error){return !owners.contains(error.first);});
    auto graph=result.body_history;graph.update_body(std::move(body));
    result.set_body_history(std::move(graph));
    return result;
}

// Reuse existing immutable publications rather than retain another full model.
// The private session copy may traverse Undo without changing the live stacks.
// Only cursor positions differ; all authored/resolved inputs, precision and
// reference-side data remain part of the exact comparison.
inline std::optional<std::vector<kernel::BodyResult>> retained_history_cursor_calculation(
        const document::DocumentSession& session,const document::PartDocument& next) {
    if(!supports_history_cursor_calculation(next))return std::nullopt;
    const auto count=next.body_operation_count_at_history_cursor();
    if(!count)return std::nullopt;
    const auto signature=[](const document::PartDocument& value) {
        auto result=value.serialized();
        result.erase("calculation_definition_fingerprint");
        result.erase("history_cursor");
        result.at("body_history").erase("cursor");
        for(auto& body:result.at("body_history").at("bodies"))body.erase("cursor");
        return result;
    };
    const auto expected=signature(next);
    auto calculation=history_cursor_calculation_document(next).value_or(next);
    const auto operations=calculation.kernel_operations(false,true);
    if(operations.size()!=count)return std::nullopt;
    const auto fingerprint=kernel::history_fingerprint(operations,count);
    auto history=session;
    // Bound lookup work even in an unusually long modeling session. A miss
    // follows the ordinary calculation path; this is only disposable reuse.
    for(unsigned attempt=0;attempt<32;++attempt) {
        const auto& cached=history.calculated_boundaries();
        if(cached.size()==count&&cached.back().source_fingerprint==fingerprint&&
                cached.back().calculation_errors.empty()&&signature(history.document())==expected)
            return cached;
        if(!history.undo())break;
    }
    return std::nullopt;
}

inline void publish_history_cursor_definitions(document::PartDocument& target,
        const document::PartDocument& calculated) {
    for(const auto& feature:calculated.history) {
        *target.find_container(feature.id)=feature;
        target.reference_errors.erase(feature.id);
        if(const auto error=calculated.reference_errors.find(feature.id);
                error!=calculated.reference_errors.end())target.reference_errors.insert(*error);
    }
    for(const auto& sketch:calculated.sketches) {
        const auto found=std::ranges::find(target.sketches,sketch.id,&sketcher::Sketch::id);
        if(found!=target.sketches.end())*found=sketch;
    }
    // Keep the full authored entry list/cursor while accepting resolved scope.
    for(const auto& body:calculated.body_history.bodies()) {
        auto original=*target.body_history.find(body.scope.id);
        original.scope=body.scope;target.body_history.update_body(std::move(original));
    }
}
}
