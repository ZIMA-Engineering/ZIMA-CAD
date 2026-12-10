#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>

namespace zima::kernel {
// State topology remains owned by the state feature. Ordinary selection and
// recolouring follow its persisted ancestry to the authored container instead.
// This also applies when displaying an already calculated native packet.
inline void associate_solid_state_display(ViewerMesh& mesh) {
    std::map<std::string_view,std::string> owners;
    const auto owner=[&](const auto& reference) -> std::string {
        if(!reference.semantic_key.starts_with("solid-state:parent:"))return {};
        if(const auto found=owners.find(reference.semantic_key);found!=owners.end())return found->second;
        std::string result,key=reference.semantic_key;
        while(const auto parent=solid_state_parent(key)) {
            result=parent->first;key=parent->second;
        }
        owners.emplace(reference.semantic_key,result);return result;
    };
    // Most published packets have no state ancestry. Reading their tags must
    // not detach shared storage or expand one exact record per triangle.
    if(std::any_of(mesh.triangle_references.cbegin(),mesh.triangle_references.cend(),
            [](const auto& face){return face.semantic_key.starts_with("solid-state:parent:");}))
        mesh.triangle_references.transform_records([&](auto& face) {
            if(auto source=owner(face);!source.empty())face.display_owner_id=std::move(source);
        });
    for(auto& edge:mesh.edges)
        if(auto source=owner(edge.reference);!source.empty())edge.display_owner_id=std::move(source);
    for(auto& point:mesh.points)
        if(auto source=owner(point.reference);!source.empty()) {
            // As with sheet states, solid vertices remain exact reference
            // targets; whole-container hover/selection must not reveal dots.
            point.display_owner_id=point.always_visible||!point.label.empty()?std::move(source):std::string{};
        }
}
} // namespace zima::kernel
