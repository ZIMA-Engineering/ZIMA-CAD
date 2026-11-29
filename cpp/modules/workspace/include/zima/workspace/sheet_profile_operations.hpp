#pragma once

#include <zima/workspace/model_calculation.hpp>

namespace zima::workspace {

// Prepare only the edited sheet feature/group against its calculated local
// input. Earlier containers must retain their already resolved definitions;
// the explicit calculation owns full ordered history resolution.
void resolve_sheet_feature_drafts(document::PartDocument&,
    const std::vector<std::string>&,kernel::ViewerReferenceGeometry);

struct PreparedSheetProfile {
    document::PartDocument document;
    // Child IDs follow the authored contour, independently of executable Body
    // history order (first Bend, start branch, end branch).
    std::vector<std::string> logical_children;
};

// Pure document preparation used by GUI/CLI commands and native tests. The
// supplied reference packet is used only to resolve the ordinary shared
// placement of the Profile's one owned Sketch.
[[nodiscard]] PreparedSheetProfile prepare_sheet_profile(
    const document::PartDocument&, document::HistoryContainer,
    sketcher::Sketch, kernel::ViewerReferenceGeometry references = {},
    bool adopt_master_width = true);

// After an explicit source-feature edit, rebuild only directly attached
// Profiles whose edge reference belongs to that source. Returns false without
// rebuilding anything when no valid dependent Profile exists.
[[nodiscard]] bool refresh_attached_sheet_profiles_from_source(
    document::PartDocument&, const std::string& source_container_id,
    const kernel::ViewerReferenceGeometry&);

// Explicit calculation only: consume current resolved native Sketches and
// targets, then propagate the generated chain in route order. No kernel calls.
[[nodiscard]] bool refresh_sheet_profile_definitions(document::PartDocument&,
    const kernel::ViewerReferenceGeometry&,const document::HistoryReferenceViews&);

// Reconcile edits made through the ordinary first Flat/Bend editor back into
// the parent route, then regenerate the stable child group. Non-master
// children retain independent Flat-end/Bend-end corrections and corner closure.
[[nodiscard]] PreparedSheetProfile prepare_sheet_profile_master_edit(
    const document::PartDocument&, document::HistoryContainer,
    sketcher::Sketch, kernel::ViewerReferenceGeometry references = {});

[[nodiscard]] bool commit_sheet_profile(
    Workspace&, const kernel::OcctKernel&, const std::string& document_id,
    document::HistoryContainer, sketcher::Sketch);

[[nodiscard]] bool commit_sheet_profile_master_edit(
    Workspace&, const kernel::OcctKernel&, const std::string& document_id,
    document::HistoryContainer, sketcher::Sketch);

// Remove only the non-geometric parent link. Ordinary generated Flats/Bends
// and their owned Sketches retain identity and executable order in one Undo
// transaction.
[[nodiscard]] bool explode_sheet_profile(
    Workspace&, const kernel::OcctKernel&, const std::string& document_id,
    const std::string& profile_id);

} // namespace zima::workspace
