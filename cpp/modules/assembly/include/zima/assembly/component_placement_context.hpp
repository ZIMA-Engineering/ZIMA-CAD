#pragma once
#include <cstddef>
#include <memory>
#include <string>

namespace zima::assembly {
class AssemblyDocument;

// Per-thread diagnostic for comparing regeneration work across nested solves.
inline thread_local std::size_t component_placement_visit_count{};
inline thread_local std::size_t component_placement_parallel_batches{};

// Disposable dependency order for a placement interaction. Native references
// remain authoritative; this object owns no alternate geometry or persistence.
class ComponentPlacementContext {
public:
    explicit ComponentPlacementContext(const AssemblyDocument&);
    ~ComponentPlacementContext();
    [[nodiscard]] bool matches(const AssemblyDocument&) const;
    // Empty root solves all. A preview solves only its root; release includes
    // its transitive followers. Returns the number of visited occurrences.
    std::size_t solve(AssemblyDocument&,const std::string& root={},bool followers=true) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
