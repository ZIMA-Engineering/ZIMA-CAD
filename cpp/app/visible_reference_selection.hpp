#pragma once
#include <zima/viewer/mesh_view.hpp>

namespace zima::app {
inline int visible_reference_pick_priority(const viewer::ViewerCandidate& candidate,viewer::SelectionFilter filter) {
    return filter==viewer::SelectionFilter::All&&candidate.kind==viewer::CandidateKind::Face&&
        candidate.geometry==viewer::CandidateGeometry::Display?-1:0;
}
inline void enable_visible_reference_selection(viewer::MeshView& view) {
    view.set_visible_reference_selection(true,true);
    view.set_candidate_priority([&view](const auto& candidate) {
        return visible_reference_pick_priority(candidate,view.selection_filter());
    });
}
}
