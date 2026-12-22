#include "part_history.hpp"

#include <zima/document/cam_definition.hpp>
#include <zima/document/linked_sketch_source.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace zima::document {
namespace {

// Entity tables include feature-owned Sketches. Only standalone Sketches
// have their own entry in the Part order and in a Body's local order.
void visit_history_objects(const PartDocument& part, const auto& visit) {
    for (const auto& feature : part.history)
        visit(PartHistoryKind::Feature, feature.id);
    for (const auto& sketch : part.sketches)
        if (sketch.owner_container_id.empty()) visit(PartHistoryKind::Sketch, sketch.id);
    for (const auto& object : part.constructions)
        visit(PartHistoryKind::Construction, object.id);
}

std::vector<PartHistoryEntry> body_order(const BodyHistoryGraph& graph) {
    std::vector<PartHistoryEntry> order;
    for (const auto& body : graph.bodies())
        order.insert(order.end(), body.entries.begin(), body.entries.end());
    return order;
}

// The index borrows IDs from the unmodified entity tables. Consuming each
// entry once checks type, membership, uniqueness and complete coverage.
void validate_order(const PartDocument& part, const std::vector<PartHistoryEntry>& order) {
    std::unordered_map<std::string_view, PartHistoryKind> remaining;
    remaining.reserve(order.size());
    visit_history_objects(part, [&](PartHistoryKind kind, const std::string& id) {
        if (id.empty() || !remaining.emplace(id, kind).second)
            throw std::runtime_error("Part history order contains an invalid entry");
    });
    for (const auto& entry : order) {
        const auto found = remaining.find(entry.id);
        if (found == remaining.end() || found->second != entry.kind)
            throw std::runtime_error("Invalid or duplicate Part history entry");
        remaining.erase(found);
    }
    if (!remaining.empty())
        throw std::runtime_error("Part history order does not cover every container");
}

}  // namespace

namespace part_history {

PartHistoryEntry read_entry(const nlohmann::json& entry) {
    const auto& kind = entry.at("kind").get_ref<const std::string&>();
    return {kind == "feature" ? PartHistoryKind::Feature
        : kind == "sketch" ? PartHistoryKind::Sketch
        : kind == "construction" ? PartHistoryKind::Construction
        : throw std::runtime_error("Invalid Part history entry kind"),
        entry.at("id").get<std::string>()};
}

void restore_order(PartDocument& part, const nlohmann::json& root) {
    const auto& rows = root.at("history_order");
    std::vector<PartHistoryEntry> order;
    order.reserve(rows.size());
    for (const auto& row : rows) order.push_back(read_entry(row));
    validate_order(part, order);
    const auto cursor = root.at("history_cursor").get<std::size_t>();
    if (cursor > order.size())
        throw std::runtime_error("Part history cursor is outside history");
    part.history_order = std::move(order);
    part.history_cursor = cursor;
}

nlohmann::json serialize_order(const PartDocument& part) {
    // Implicit order is allowed only on the in-memory authoring path.
    std::vector<PartHistoryEntry> implicit;
    if (part.history_order.empty()) {
        visit_history_objects(part, [&](PartHistoryKind kind, const std::string& id) {
            implicit.push_back({kind, id});
        });
    }
    const auto& order = part.history_order.empty() ? implicit : part.history_order;
    validate_order(part, order);
    auto rows = nlohmann::json::array();
    for (const auto& entry : order) {
        rows.push_back({
            {"kind", entry.kind == PartHistoryKind::Feature ? "feature"
                : entry.kind == PartHistoryKind::Sketch ? "sketch" : "construction"},
            {"id", entry.id}});
    }
    return rows;
}

}  // namespace part_history

void PartDocument::validate_body_ownership() const {
    validate_linked_sketch_sources(*this);
    body_history.validate();
    if (body_history.bodies().empty()) return;
    std::map<std::string, PartHistoryKind> expected;
    visit_history_objects(*this, [&](PartHistoryKind kind, const std::string& id) {
        expected.emplace(id, kind);
    });
    for (const auto& body : body_history.bodies()) {
        std::set<std::string> preceding;
        for (const auto& entry : body.entries) {
            if(const auto* copy=find_container(entry.id);copy&&copy->feature_kind==FeatureKind::DerivedCopy &&
                !(copy->derived_copy.source_ids.empty() && removed_reference_states.contains(copy->id))) {
                for(const auto& source:copy->derived_copy.source_ids) {
                    if(!preceding.contains(source))
                        throw std::invalid_argument("Every copy source must precede its copy in the same Body.");
                    if(!find_container(source))
                        throw std::invalid_argument("Copy sources must be solid features.");
                }
            }
            preceding.insert(entry.id);
            const auto found = expected.find(entry.id);
            if (found == expected.end() || found->second != entry.kind)
                throw std::invalid_argument("Body history references a missing or mismatched container");
            expected.erase(found);
        }
    }
    if (!expected.empty()) throw std::invalid_argument("Every Part container must belong to a body");
    for(const auto& body:body_history.bodies())if(body.cam) {
        const auto boundary=std::ranges::find(body_history.order(),body.scope.id);
        for(const auto& id:cam_input_sketch_ids(*body.cam)) {
            const auto sketch=std::ranges::find(sketches,id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end()) {
                if(find_container(id)||body_history.find(id)||body_history.find_boolean(id))
                    throw std::invalid_argument("CAM requires Sketch references.");
                continue; // Missing sources remain repairable in their authored setup.
            }
            const auto* owner=body_owner_for_object(id);
            if(!owner||owner->kind()!=BodyKind::Material||
               std::ranges::find(body_history.order(),owner->scope.id)>=boundary)
                throw std::invalid_argument("CAM Sketches must precede their setup.");
        }
    }
    if (body_order(body_history) != history_order)
        throw std::invalid_argument("Part history order must follow its body ownership");
}

void PartDocument::erase_history_object(const std::string& id) {
    if (id.empty()) throw std::invalid_argument("Cannot delete an empty object ID");
    const auto erase_owned_textures=[](PartDocument& document,const std::set<std::string>& removed){
        std::set<std::string> symbols;
        for(const auto& feature:document.history)
            if(removed.contains(feature.id)&&feature.feature_kind==FeatureKind::MechKeyway){
                if(!feature.mech_keyway.walls_symbol_id.empty())symbols.insert(feature.mech_keyway.walls_symbol_id);
                if(!feature.mech_keyway.floor_symbol_id.empty())symbols.insert(feature.mech_keyway.floor_symbol_id);
            }
        std::erase_if(document.symbol_annotations,[&](const auto& value){return symbols.contains(value.symbol.id);});
    };
    if(body_history.find(id)||body_history.find_boolean(id)) {
        auto next=*this;
        std::set<std::string> removed{id};
        if(const auto* body=next.body_history.find(id))
            for(const auto& entry:body->entries)removed.insert(entry.id);
        auto graph=next.body_history;
        graph.erase_step(id);
        erase_owned_textures(next,removed);
        std::erase_if(next.history,[&](const auto& entry){return removed.contains(entry.id);});
        std::erase_if(next.constructions,[&](const auto& entry){return removed.contains(entry.id);});
        std::erase_if(next.sketches,[&](const auto& sketch){return removed.contains(sketch.id)||removed.contains(sketch.owner_container_id);});
        next.set_body_history(std::move(graph));
        *this=std::move(next);
        return;
    }
    auto next = *this;
    std::set<std::string> removed{id};
    if(const auto* selected=next.find_container(id)) {
        if(!selected->mechanics_binding().parent_id.empty())
            throw std::invalid_argument("Decompose the MECH feature before editing its children");
        if(is_mechanics_compound(selected->feature_kind))
            for(const auto& feature:next.history)
                if(feature.mechanics_binding().parent_id==selected->id)removed.insert(feature.id);
        if(!selected->sheet_profile_binding.parent_id.empty())
            throw std::invalid_argument(
                "Edit or delete this generated feature through its parent Profile.");
        if(selected->feature_kind==FeatureKind::SheetProfile)
            for(const auto& feature:next.history)
                if(feature.sheet_profile_binding.parent_id==selected->id)
                    removed.insert(feature.id);
    }
    for(auto& conversion:next.history) {
        if(conversion.feature_kind!=FeatureKind::SheetFromBody)continue;
        auto& definition=conversion.sheet_from_body;
        const auto binding=std::ranges::find(definition.child_bindings,id,
            &SheetFromBodyChildBinding::feature_id);
        if(binding!=definition.child_bindings.end()) {
            definition.child_bindings.erase(binding);
            std::erase(definition.generated_features,id);
            // Deleting the material root deliberately leaves the conversion
            // boundary active. It continues to exclude the source solid and
            // therefore publishes the established empty-material state.
            if(definition.child_bindings.empty()) {
                definition.source_face={};
                definition.included_faces.clear();
                definition.rip_sketches.clear();
            } else if(
                    std::ranges::none_of(definition.child_bindings,
                        &SheetFromBodyChildBinding::root))
                definition.child_bindings.front().root=true;
            continue;
        }
        for(auto& source:definition.child_bindings) {
            const bool lost_face=std::ranges::any_of(source.faces,
                [&](const auto& face) {
                    return removed.contains(face.reference.owner_id);
                });
            const bool lost_edge=std::ranges::any_of(source.edges,
                [&](const auto& edge) {
                    return removed.contains(edge.reference.owner_id);
                });
            if(lost_face||lost_edge)source.references_valid=false;
        }
    }
    erase_owned_textures(next,removed);
    std::erase_if(next.history, [&](const auto& entry) { return removed.contains(entry.id); });
    std::erase_if(next.constructions, [&](const auto& entry) { return removed.contains(entry.id); });
    std::erase_if(next.sketches, [&](const auto& sketch) {
        return removed.contains(sketch.id) || removed.contains(sketch.owner_container_id);
    });
    if (const auto* owner = next.body_history.owner(id)) {
        auto body = *owner;
        const auto old_entries=body.entries;
        std::erase_if(body.entries,[&](const auto& value) {
            return removed.contains(value.id);
        });
        const auto removed_before=std::ranges::count_if(
            old_entries.begin(),old_entries.begin()+
                static_cast<std::ptrdiff_t>(body.cursor),
            [&](const auto& value){return removed.contains(value.id);});
        body.cursor-=std::min(body.cursor,
            static_cast<std::size_t>(removed_before));
        auto graph = next.body_history;
        graph.update_body(std::move(body));
        next.set_body_history(std::move(graph));
    } else {
        const auto cursor = next.effective_history_cursor();
        const auto entry = std::ranges::find_if(next.history_order,
            [&](const auto& value) { return value.id == id; });
        const auto index = static_cast<std::size_t>(entry - next.history_order.begin());
        std::erase_if(next.history_order, [&](const auto& value) { return value.id == id; });
        next.set_history_cursor(cursor - (index < cursor ? 1U : 0U));
        next.validate_body_ownership();
    }
    *this = std::move(next);
}

void PartDocument::synchronize_derived_copy_sources() {
    for(auto& feature:history)if(feature.feature_kind==FeatureKind::DerivedCopy) {
        std::vector<const HistoryContainer*> sources;
        for(const auto& id:feature.derived_copy.source_ids)
            if(const auto* source=find_container(id))sources.push_back(source);
        if(sources.size()!=feature.derived_copy.source_ids.size()) {
            if(removed_reference_states.contains(feature.id))continue;
            throw std::runtime_error("Copy source feature is missing.");
        }
        feature.derived_copy.subtract_source=!sources.empty()&&
            std::ranges::all_of(sources,[](const auto* source) {
                return source->combine_mode==CombineMode::Subtract;
            });
        feature.combine_mode=feature.derived_copy.subtract_source?
            CombineMode::Subtract:CombineMode::Add;
    }
    const auto bodies=body_history.bodies();
    for(auto body:bodies)if(body.derived_copy) {
        const auto* source=body.derived_copy->source_ids.size()==1?
            find_container(body.derived_copy->source_ids.front()):nullptr;
        const bool subtract=source&&source->combine_mode==CombineMode::Subtract;
        if(body.derived_copy->subtract_source!=subtract) {
            body.derived_copy->subtract_source=subtract;body_history.update_body(std::move(body));
        }
    }
}

void PartDocument::set_body_history(BodyHistoryGraph graph) {
    auto next = *this;
    next.body_history = std::move(graph);
    next.synchronize_derived_copy_sources();
    next.history_order = body_order(next.body_history);
    next.history_cursor = next.history_order.size();
    next.validate_body_ownership();
    *this = std::move(next);
}

HistoryContainer* PartDocument::find_container(const std::string& id) {
    const auto found = std::find_if(history.begin(), history.end(),
        [&](const HistoryContainer& container) { return container.id == id; });
    return found == history.end() ? nullptr : &*found;
}

std::size_t PartDocument::effective_history_cursor() const {
    if (const auto* active = body_history.find(body_history.active_body_id())) {
        std::size_t offset{};
        for (const auto& body : body_history.bodies()) {
            if (body.scope.id == active->scope.id) return offset + body.cursor;
            offset += body.entries.size();
        }
    }
    return std::min(history_cursor, history_order.size());
}

std::size_t PartDocument::body_operation_count_at_history_cursor() const {
    if (history_order.empty()) {
        return static_cast<std::size_t>(std::count_if(history.begin(),
            history.end(), [](const auto& container) {
                return publishes_body_operation(&container);
            }));
    }
    std::size_t count{};
    const auto cursor = effective_history_cursor();
    for (std::size_t index = 0; index < cursor; ++index) {
        const auto& entry = history_order[index];
        if (entry.kind != PartHistoryKind::Feature) continue;
        const auto* container = find_container(entry.id);
        if (publishes_body_operation(container)) ++count;
    }
    return count;
}

void PartDocument::set_history_cursor(std::size_t cursor) {
    if (const auto* active = body_history.find(body_history.active_body_id())) {
        std::size_t offset{};
        for (const auto& body : body_history.bodies()) {
            if (body.scope.id == active->scope.id) break;
            offset += body.entries.size();
        }
        if (cursor < offset || cursor > offset + active->entries.size())
            throw std::invalid_argument("History cursor must remain in the active body");
        body_history.set_history_cursor(active->scope.id, cursor - offset);
    }
    history_cursor = std::min(cursor, history_order.size());
}

void PartDocument::insert_history_entry(PartHistoryKind kind, std::string id) {
    if (!body_history.bodies().empty()) {
        auto graph = body_history;
        graph.insert({kind, id});
        auto order = body_order(graph);
        body_history = std::move(graph);
        history_order = std::move(order);
        history_cursor = effective_history_cursor();
        return;
    }
    const auto cursor = effective_history_cursor();
    history_order.insert(history_order.begin() + static_cast<std::ptrdiff_t>(cursor),
        PartHistoryEntry{kind, std::move(id)});
    history_cursor = cursor + 1;
}

const HistoryContainer* PartDocument::find_container(const std::string& id) const {
    const auto found = std::find_if(history.begin(), history.end(),
        [&](const HistoryContainer& container) { return container.id == id; });
    return found == history.end() ? nullptr : &*found;
}

std::string PartDocument::next_numbered_name(
    std::string_view prefix, std::string_view excluded_id) const {
    const auto has_number = [&](const std::string& name, std::size_t number) {
        if (!name.starts_with(prefix) || name.size() <= prefix.size() + 1 ||
            name[prefix.size()] != ' ') return false;
        const auto suffix = std::string_view(name).substr(prefix.size() + 1);
        std::size_t parsed{};
        const auto [end, error] = std::from_chars(
            suffix.data(), suffix.data() + suffix.size(), parsed);
        return error == std::errc{} && end == suffix.data() + suffix.size() &&
            parsed == number;
    };
    const auto used = [&](const std::string& candidate, std::size_t number) {
        return std::ranges::any_of(history, [&](const auto& item) {
                   return item.id != excluded_id &&
                       (item.name == candidate || has_number(item.name, number));
               }) ||
            std::ranges::any_of(constructions, [&](const auto& item) {
                return item.id != excluded_id &&
                    (item.name == candidate || has_number(item.name, number));
            }) ||
            std::ranges::any_of(body_history.bodies(), [&](const auto& item) {
                return item.scope.id != excluded_id &&
                    (item.name == candidate || has_number(item.name, number));
            }) ||
            std::ranges::any_of(body_history.booleans(), [&](const auto& item) {
                return item.id != excluded_id &&
                    (item.name == candidate || has_number(item.name, number));
            });
    };
    for (std::size_t number = 1;; ++number) {
        auto suffix = std::to_string(number);
        if (suffix.size() < 2) suffix.insert(0, 2 - suffix.size(), '0');
        auto candidate = std::string(prefix) + " " + suffix;
        if (!used(candidate, number)) return candidate;
    }
}

std::optional<std::size_t> PartDocument::history_index(
    const std::string& id) const {
    const auto found = std::find_if(history.begin(), history.end(),
        [&](const HistoryContainer& container) { return container.id == id; });
    if (found == history.end()) return std::nullopt;
    return static_cast<std::size_t>(std::distance(history.begin(), found));
}

}  // namespace zima::document
