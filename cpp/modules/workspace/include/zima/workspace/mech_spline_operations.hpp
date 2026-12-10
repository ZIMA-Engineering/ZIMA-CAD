#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/occt_kernel.hpp>

namespace zima::workspace {
struct MechSplineDraft {
    document::HistoryContainer parent,cut,pattern;
    sketcher::Sketch section;
};
[[nodiscard]] document::HistoryContainer create_mech_spline();
[[nodiscard]] MechSplineDraft resolve_mech_spline_draft(document::HistoryContainer,
    const kernel::ViewerReferenceGeometry&,document::HistoryContainer cut={},document::HistoryContainer pattern={});
[[nodiscard]] std::vector<kernel::ViewerEdge> mech_spline_preview_edges(
    const MechSplineDraft&,const document::PartDocument* reference_document=nullptr,
    const kernel::ViewerMesh& input_mesh={});
[[nodiscard]] std::vector<kernel::ViewerEdge> pattern_mech_spline_preview_edges(
    const MechSplineDraft&,const std::vector<kernel::ViewerEdge>& tool_wire);
[[nodiscard]] document::PartDocument prepare_mech_spline(const document::PartDocument&,
    document::HistoryContainer,const kernel::ViewerReferenceGeometry&);
[[nodiscard]] bool refresh_mech_splines(document::PartDocument&,
    const kernel::ViewerReferenceGeometry&,const document::HistoryReferenceViews&);
[[nodiscard]] bool commit_mech_spline(Workspace&,const kernel::OcctKernel&,
    const std::string& document_id,document::HistoryContainer);
}
