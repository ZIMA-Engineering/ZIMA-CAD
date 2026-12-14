#pragma once
#include <zima/document/part_document.hpp>
#include <algorithm>
#include <set>
#include <string_view>

namespace zima::document::figure {
// The frozen shape and its full reference packet remain available for
// modeling. A rig's individual triangles are not design edges.
inline constexpr std::string_view glbPrefix = "data:model/gltf-binary;base64,";
inline bool embedded(std::string_view source) { return source.starts_with(glbPrefix); }

inline void hide_facets(kernel::ViewerMesh& mesh,const PartDocument& doc, bool drawing=false) {
    std::set<std::string> owners;
    for(const auto& item:doc.history)
        if(item.feature_kind==FeatureKind::ImportedStep && embedded(item.imported_step.source_path))
            owners.insert(item.id);
    if(owners.empty())return;
    const auto facet=[&](const auto& item) {
        return owners.contains(item.reference.owner_id)&&item.reference.semantic_key.starts_with("stl:");
    };
    std::erase_if(mesh.edges,facet);
    std::erase_if(mesh.points,facet);
    if(drawing) {
        std::erase_if(mesh.original_references.edges,facet);
        std::erase_if(mesh.original_references.points,facet);
    }
}
} // namespace zima::document::figure
