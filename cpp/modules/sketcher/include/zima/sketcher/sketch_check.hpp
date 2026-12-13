#pragma once

#include <zima/sketcher/sketch.hpp>
#include <zima/sketcher/point_ownership.hpp>
#include <algorithm>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace zima::sketcher {

// Reuse the actual edit, including its branch choices, duplicate checks and
// rank test. A failed trial must never be published to the active sketch.
class SketchCheck {
public:
    using Edit = std::function<void(Sketch&)>;
    enum class Action { Keep, Remove, Reference };
    struct Row {
        std::string key;
        bool can_reference{};
        Action action{Action::Keep};
    };
    Sketch original;
    std::vector<Row> rows;
    std::set<std::string> conflict;
    std::optional<Sketch> solution;
    SolveResult status{};
    Edit pending;
    std::string pending_dimension;
    std::size_t trials{};

    explicit SketchCheck(const Sketch& source, Edit edit = {}, std::string dimension = {})
        : original(source), pending(std::move(edit)), pending_dimension(std::move(dimension)) {
        for (const auto& d : source.dimensions)
            if (!d.suppressed && d.id != pending_dimension && (!pending || d.driving))
                rows.push_back({"dimension:" + d.id, d.driving && !d.locked});
        for (const auto& c : source.constraints)
            if (!c.suppressed) rows.push_back({"constraint:" + c.id});
        const auto read_only = externally_linked_point_ids(source);
        for (const auto& p : source.points)
            if (p.fixed && !read_only.contains(p.id)) rows.push_back({"fixed:" + p.id});
        evaluate();
    }

    [[nodiscard]] bool changed() const {
        return pending || std::ranges::any_of(rows, [](const auto& r) { return r.action != Action::Keep; });
    }

    void evaluate() {
        solution.reset();
        conflict.clear();
        status = {};
        auto draft = original;
        for (const auto& row : rows) {
            if (row.action == Action::Keep) continue;
            const auto id = row.key.substr(row.key.find(':') + 1);
            if (row.key.starts_with("fixed:")) draft.set_point_fixed(id, false);
            else if (row.key.starts_with("constraint:")) draft.remove_constraint(id);
            else if (row.action == Action::Remove) {
                draft.remove_dimension(id);
                std::erase_if(draft.dimension_layouts, [&](const auto& layout) {
                    return layout.owner_id == draft.id && layout.semantic_key == row.key;
                });
            } else {
                if (!row.can_reference) throw std::invalid_argument("Invalid reference dimension");
                auto found = std::ranges::find(draft.dimensions, id, &SketchDimension::id);
                if (found == draft.dimensions.end()) throw std::invalid_argument("Sketch dimension does not exist");
                auto d = *found;
                d.driving = false;
                draft.apply_dimension(d);
            }
        }
        // Run the pending command on the exact draft used for confirmation.
        auto attempt = draft;
        if (!pending || accepts(attempt)) {
            status = attempt.solve();
            if (status.status != SolveStatus::Invalid && status.status != SolveStatus::Conflicting)
                solution = std::move(attempt);
            return;
        }

        // Find an inclusion-minimal blocking set by dropping chunks of equations.
        // Changes here are probes only. Neither external sources nor structural
        // incidence are removed. A command that still fails on free geometry
        // is not diagnosed as a user-removable conflict.
        std::vector<std::string> keys;
        for (const auto& r : rows)
            if (r.action == Action::Keep) keys.push_back(r.key);
        if (keys.empty() || !works_without(draft, std::set<std::string>(keys.begin(), keys.end()))) return;
        std::set<std::string> dropped;
        auto shrink = [&](auto&& recurse, std::size_t first, std::size_t last) -> void {
            auto probe = dropped;
            probe.insert(keys.begin() + first, keys.begin() + last);
            // If the remaining equations still block the edit, this chunk is unnecessary.
            if (!works_without(draft, probe)) {
                dropped = std::move(probe);
                return;
            }
            if (last == first + 1) {
                conflict.insert(keys[first]);
                return;
            }
            const auto mid = first + (last - first) / 2;
            recurse(recurse, first, mid);
            recurse(recurse, mid, last);
        };
        shrink(shrink, 0, keys.size());
    }

private:
    bool accepts(Sketch& trial) {
        ++trials;
        try {
            pending(trial);
            trial.refresh_curve_dependencies();
            trial.validate();
            return true;
        } catch (const std::invalid_argument&) {
            return false;
        } catch (const std::runtime_error&) {
            return false;
        }
    }

    bool works_without(Sketch trial, const std::set<std::string>& keys) {
        const auto omit = [&](const std::string& key) { return keys.contains(key); };
        std::erase_if(trial.constraints, [&](const auto& c) { return omit("constraint:" + c.id); });
        std::erase_if(trial.dimensions, [&](const auto& d) { return omit("dimension:" + d.id); });
        for (auto& p : trial.points) if (p.fixed && omit("fixed:" + p.id)) p.fixed = false;
        return accepts(trial);
    }
};
} // namespace zima::sketcher
