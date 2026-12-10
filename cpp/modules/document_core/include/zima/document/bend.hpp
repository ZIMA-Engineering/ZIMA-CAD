#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/metadata.hpp>

namespace zima::document {
[[nodiscard]] bool sheet_attachment_at_midpoint(
    const std::vector<ConstructionReference>& references);
// Explicitly change the owned profile from endpoint offsets/contacts to its
// own signed distances from the edge midpoint. Never run during regeneration.
void center_sheet_attachment_profile(sketcher::Sketch&,bool flat,bool already_reframed=false);
void restore_sheet_endpoint_profile(sketcher::Sketch&,bool flat,bool preserve_geometry=false);
// Sheet edge attachment consumes the actual calculated input boundary, including
// cut fragments, their joining faces and endpoints. No topology is reconstructed.
[[nodiscard]] kernel::ViewerReferenceGeometry sheet_attachment_reference_geometry(
    const kernel::ViewerMesh&);
// Native sheet attachment consumes persisted adjacency and endpoint identities.
[[nodiscard]] std::vector<ConstructionReference> bend_sheet_references(
    const kernel::ViewerEdge&, const kernel::VertexReference& start = {});
// Resolve the persisted physical endpoint choice after a later Boolean has
// replaced one native endpoint identity by an older contributing vertex.
[[nodiscard]] kernel::VertexReference current_sheet_attachment_anchor(
    const kernel::ViewerEdge&,const Placement&);
// Several Boolean fragments may retain one original edge identity. Prefer the
// fragment that still owns the persisted endpoint, then any complete native
// endpoint pair, instead of accepting the first incomplete display fragment.
[[nodiscard]] const kernel::ViewerEdge* current_sheet_attachment_edge(
    const std::vector<ConstructionReference>&,
    const kernel::ViewerReferenceGeometry&);
void update_bend_sheet_profile(HistoryContainer&,sketcher::Sketch&,
    const kernel::ViewerReferenceGeometry&,const std::string& document_id);
void update_sheet_edge_profile(const Placement&,double& thickness,sketcher::Sketch&,
    const kernel::ViewerReferenceGeometry&,const std::string& document_id,
    bool retain_midpoint_endpoints=false);
// Rebase an existing Revolution profile only when its unchanged source edge
// switches between its two endpoints and midpoint. Source edits still move the
// attached feature normally. old_frame is Origin, X, Y, normal.
bool preserve_sheet_revolution_anchor_geometry(sketcher::Sketch&,
    const std::array<kernel::Vec3,4>& old_frame,const Placement&,
    const kernel::ViewerReferenceGeometry&);
void initialize_sheet_revolution(HistoryContainer&,sketcher::Sketch&,const SheetMetalDefaults&);
void validate_sheet_revolution(const HistoryContainer&,const sketcher::Sketch&);
// Edge-first attachment uses the narrow planar joining face as the start
// profile plane (local XY). The sign aligns profile +Y into that face.
// Consumes only persisted original viewer references; no kernel calculation.
[[nodiscard]] std::optional<double> bend_attachment_profile_direction(
    const std::vector<ConstructionReference>&, const kernel::ViewerReferenceGeometry&);
void initialize_bend_start_profile(sketcher::Sketch&, double width);
// General-placement width controls edit the existing start-profile coordinates.
// Symmetry is an ordinary native Sketch constraint, not a second width model.
struct BendWidthState {
    std::array<double,2> sides{};
    std::array<bool,2> editable{};
    bool symmetric{};
    bool symmetry_editable{};
};
[[nodiscard]] std::optional<BendWidthState> bend_width_state(const sketcher::Sketch&);
[[nodiscard]] bool set_bend_width(sketcher::Sketch&,std::size_t side,double value);
[[nodiscard]] bool set_bend_width_symmetric(sketcher::Sketch&,bool enabled);
// Display-only default layout; never changes equations or persisted side choices.
[[nodiscard]] sketcher::Sketch bend_offset_dimension_display(sketcher::Sketch);
// Creation-time layout only; preserve the width and all authored identities.
void orient_bend_start_toward_edge(sketcher::Sketch&, const Placement&, const kernel::ViewerReferenceGeometry&);
[[nodiscard]] BendParameters resolved_bend_parameters(const HistoryContainer&, const SheetMetalDefaults&);
void prepare_bend_sketches(HistoryContainer&,const sketcher::Sketch&,const SheetMetalDefaults&);
void accept_bend_sketch(HistoryContainer&,const sketcher::Sketch&,std::size_t,sketcher::Sketch,const SheetMetalDefaults&);
[[nodiscard]] std::array<double,2> bend_profile_extensions(const HistoryContainer&);
void set_bend_profile_extensions(HistoryContainer&,double first,double last);
// Change the coordinate basis, preserving the solved endpoint geometry and
// native identities. An empty basis releases absolute endpoint corrections.
void rebase_bend_profile_extensions(HistoryContainer&,const sketcher::Sketch&,
    std::optional<std::array<double,2>>,const SheetMetalDefaults&);
// Local-X material interval at the calculated Bend end.  Profile-owned Bends
// use a target-driven reference interval plus the ordinary signed endpoint
// differences; ordinary Bends retain their start interval as the reference.
[[nodiscard]] std::array<double,2> bend_end_profile_interval(const HistoryContainer&);
void set_bend_end_profile_reference_interval(HistoryContainer&,double first,double last);
[[nodiscard]] kernel::FeatureGroupRequest bend_request(const HistoryContainer&, const sketcher::Sketch&, const SheetMetalDefaults&);
[[nodiscard]] kernel::SheetMaterialDefinition bend_material_definition(const HistoryContainer&,const sketcher::Sketch&,const SheetMetalDefaults&);
[[nodiscard]] kernel::ViewerMesh bend_preview(const HistoryContainer&, const sketcher::Sketch&, const SheetMetalDefaults&);
}
