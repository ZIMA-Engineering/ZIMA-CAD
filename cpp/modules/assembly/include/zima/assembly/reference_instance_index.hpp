#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/document/placement_types.hpp>
#include <memory>

namespace zima::assembly {
class AssemblyDocument;

// Command-scoped lookup over immutable source-local packets. Repeated Parts
// share one geometry index; occurrences retain only identity and placement.
// The snapshot owns its inputs. Rebuild it after source/visibility/pose changes;
// lazy lookup preparation belongs to the calling thread, like the native index.
class ReferenceInstanceIndex {
public:
    explicit ReferenceInstanceIndex(const AssemblyDocument&);
    [[nodiscard]] bool contains(const document::ConstructionReference&) const;
    [[nodiscard]] kernel::ViewerReferenceGeometry select(
        const std::vector<document::ConstructionReference>&,
        bool retain_local_annotations = false) const;
    [[nodiscard]] std::size_t source_count() const;
    [[nodiscard]] std::size_t occurrence_count() const;
private:
    struct Data;
    std::shared_ptr<Data> data_;
};
}
