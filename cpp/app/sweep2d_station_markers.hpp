#pragma once
#include "sweep_station_label.hpp"
#include <zima/document/part_document.hpp>
#include <map>

namespace zima::app {
// Properties and its table describe the same native per-side stations. Merge
// labels only by the authored junction identity, never by display proximity.
inline void append_sweep2d_station_markers(kernel::ViewerMesh& mesh,
        const document::HistoryContainer& container) {
    std::erase_if(mesh.points,[](const auto& p){return p.reference.semantic_key.starts_with("sweep2d:path-start:");});
    std::erase_if(mesh.constraint_markers,[](const auto& p){return p.reference.semantic_key.starts_with("sweep2d:path-start:");});
    std::map<std::string,std::size_t> marker_indices;
    for(const auto& station:document::PartDocument::sweep2d_route(container).stations) {
        const auto label=sweep_station_label(station.label).toStdString();
        if(const auto found=marker_indices.find(station.point_id);found!=marker_indices.end()) {
            mesh.constraint_markers[found->second].label+=" / "+label;
            continue;
        }
        const kernel::EdgeReference ref{container.id,"sweep2d:path-node:"+station.point_id,{}};
        marker_indices.emplace(station.point_id,mesh.constraint_markers.size());
        mesh.points.push_back({station.origin,{ref.owner_id,ref.semantic_key,{}}});
        mesh.constraint_markers.push_back({station.origin,label,ref,{}});
    }
}
}
