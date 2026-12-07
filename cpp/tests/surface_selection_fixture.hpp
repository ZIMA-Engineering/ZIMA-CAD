#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <set>
#include <algorithm>

namespace zima::test {
// Enumerate existing identities only; native surfaces remain the geometry.
inline std::vector<kernel::FaceReference> retained_solid_faces(
        const kernel::BodyResult& input,
        const std::vector<kernel::FaceReference>& excluded = {}) {
    std::set<std::pair<std::string,std::string>> seen;
    std::vector<kernel::FaceReference> result;
    for(const auto& face:input.mesh.triangle_references)
        if(face.valid()&&!face.surface_result&&
            std::ranges::none_of(excluded,[&](const auto& other){
                return face.owner_id==other.owner_id&&face.semantic_key==other.semantic_key;})&&
            seen.emplace(face.owner_id,face.semantic_key).second)
            result.push_back(face);
    return result;
}
}
