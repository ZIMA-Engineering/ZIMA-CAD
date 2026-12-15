#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <functional>
#include <vector>

namespace zima::drawing::detail {
// Surface lookups require one visit per consecutive shared record. Preserve
// order and distinct records even if they have the same topology labels.
// Triangle-level visibility and trimming still use the full index array.
inline auto face_records(const kernel::FaceReferenceArray& faces) {
    std::vector<std::reference_wrapper<const kernel::FaceReference>> records;
    records.reserve(faces.record_count());
    const kernel::FaceReference* previous=nullptr;
    for(const auto& face:faces)if(&face!=previous) {
        records.emplace_back(face);
        previous=&face;
    }
    return records;
}
}
