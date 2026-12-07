#pragma once
#include <zima/viewer/picking.hpp>
#include "sketch_profile_wire.hpp"

namespace zima::app {
inline int visible_occurrence_pick_priority(const viewer::ViewerCandidate& candidate,
        const kernel::ViewerMesh& mesh) {
    // Visible annotations keep their direct editing/inspection gesture.
    if(candidate.kind==viewer::CandidateKind::Dimension||candidate.kind==viewer::CandidateKind::Symbol)return -2;
    if(candidate.kind==viewer::CandidateKind::Container&&
            candidate.geometry==viewer::CandidateGeometry::Display&&candidate.geometry_index<mesh.edges.size()) {
        const auto& edge=mesh.edges[candidate.geometry_index];
        // Inactive Sketch profiles are visibly drawn as overlays. Offer the
        // authored wire ahead of the component under it; source/hidden model
        // edges still retain the ordinary component-first candidate cycle.
        if(edge.overlay&&edge.display_owner_id==candidate.owner_id&&
                edge.reference.instance_path==candidate.instance_path&&native_sketch_profile_edge(edge))return -2;
    }
    // Display hits retain their existing ray-depth order. Construction and
    // original-source candidates remain available through the shared cycle.
    return candidate.kind==viewer::CandidateKind::Occurrence&&
        candidate.geometry==viewer::CandidateGeometry::Display?-1:0;
}
}
