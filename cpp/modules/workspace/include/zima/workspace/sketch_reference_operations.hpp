#pragma once
#include <zima/workspace/sketch_operations.hpp>

namespace zima::workspace {
// Part references to other Parts are temporary unless their exact occurrence
// is a Skeleton. Assembly-owned references retain the ordinary dependency rules.
[[nodiscard]] bool persistent_sketch_reference_source(
    const Workspace&,const std::string& document,const sketcher::SketchExternalReference&);
[[nodiscard]] std::vector<std::string> new_temporary_sketch_reference_ids(
    const Workspace&,const std::string& document,
    const std::vector<sketcher::SketchExternalReference>& before,const sketcher::Sketch& pending);
// Finish an editing boundary: preserve previous bindings, retire only newly
// authored temporary bindings, and keep evaluated native geometry unchanged.
// Callers own the ordinary draft/Undo transaction. No source is loaded or solved.
[[nodiscard]] std::size_t retire_temporary_sketch_references(
    const Workspace&,const std::string& document,const sketcher::Sketch& before,sketcher::Sketch& pending);
// Owned General Surface/Loft Sketch definitions are parent-local; their interactive
// display Sketch is already in Body coordinates. Consumers declare the frame.
enum class SketchIntersectionFrame { Definition, Body };
// Query a command-local parent snapshot with the ordinary native curve and
// branch identities. The snapshot is never committed to the source document.
[[nodiscard]] std::vector<sketcher::SketchExternalReference> prepare_owned_sketch_curve_intersection_branches(
    const document::PartDocument&,const document::HistoryContainer&,const sketcher::Sketch&,
    const kernel::EdgeReference&,const std::string& draft_body_id);
[[nodiscard]] std::vector<sketcher::SketchExternalReference> prepare_sketch_curve_intersection_branches(
    const Workspace&,const std::string& document,const sketcher::Sketch&,const kernel::EdgeReference&,
    const std::string& draft_body_id = {},bool draft_section = false);
[[nodiscard]] std::vector<sketcher::SketchExternalReference> calculate_part_sketch_curve_intersections(
    const document::DocumentSession&,const sketcher::Sketch&);
[[nodiscard]] std::vector<sketcher::SketchExternalReference> calculate_context_sketch_curve_intersections(
    const Workspace&,const std::string& document,const sketcher::Sketch&,const document::PartDocument* candidate_part = nullptr,
    const Workspace* authoritative_sources = nullptr);
// Explicit source choice/calculation only. Results use the declared Sketch
// frame; an owned Sketch definition retains its parent-local frame.
[[nodiscard]] kernel::ViewerReferenceGeometry part_sketch_face_intersection(
    const kernel::OcctKernel&,const document::DocumentSession&,const sketcher::Sketch&,
    const kernel::FaceReference&,const std::string& draft_body_id = {},
    SketchIntersectionFrame = SketchIntersectionFrame::Definition);
[[nodiscard]] std::vector<sketcher::SketchExternalReference> prepare_sketch_intersection_branches(
    const Workspace&,const kernel::OcctKernel&,const std::string& document,const sketcher::Sketch&,
    const kernel::FaceReference& offered,const kernel::FaceReference& original,
    const std::string& draft_body_id = {},bool draft_section = false);
[[nodiscard]] std::vector<sketcher::SketchExternalReference> calculate_part_sketch_intersections(
    const kernel::OcctKernel&,const document::DocumentSession&,const sketcher::Sketch&);
[[nodiscard]] kernel::ViewerReferenceGeometry assembly_sketch_face_intersection(
    const Workspace&,const kernel::OcctKernel&,const std::string& document,const sketcher::Sketch&,
    const sketcher::SketchExternalReference& source,const kernel::FaceReference& offered,
    const document::PartDocument* candidate_part = nullptr,const std::string& draft_body_id = {},
    SketchIntersectionFrame = SketchIntersectionFrame::Definition);
[[nodiscard]] std::vector<sketcher::SketchExternalReference> calculate_assembly_sketch_intersections(
    const kernel::OcctKernel&,const assembly::AssemblyDocument&,const sketcher::Sketch&,
    const Workspace* authoritative_sources = nullptr);
[[nodiscard]] bool refresh_context_sketch_intersections(
    const Workspace&,const kernel::OcctKernel&,document::PartDocument&);
// Validate the same ownership/dependency contract as ordinary reference entry,
// without projecting a face outline before the explicit intersection query.
[[nodiscard]] sketcher::SketchExternalReference prepare_sketch_intersection_source(
    const Workspace&,const std::string& document,const sketcher::Sketch&,const kernel::FaceReference& original,
    const std::string& draft_body_id = {},bool draft_section = false);
[[nodiscard]] sketcher::SketchExternalReference prepare_sketch_curve_intersection_source(
    const Workspace&,const std::string& document,const sketcher::Sketch&,const kernel::EdgeReference&,
    const std::string& draft_body_id = {},bool draft_section = false);
// Project persisted ZIMA viewer data into a Sketch; never calls the solid kernel.
// Shared by interactive reference picking and explicit command input.
void populate_external_reference_cache(const sketcher::Sketch&,
    sketcher::SketchExternalReference&,const kernel::ViewerReferenceGeometry&);
// Supply draft_body_id only for a dialog-owned Part Sketch. Projection uses
// the existing Body coordinate transform; no placement or history is changed.
// draft_section identifies an uncommitted Section Sketch in document coordinates.
[[nodiscard]] sketcher::SketchExternalReference prepare_sketch_external_reference(
    const Workspace&,const std::string& document,const sketcher::Sketch&,
    sketcher::ExternalReferenceKind,const std::string& owner,const std::string& key,
    const std::string& instance_path, const std::string& draft_body_id = {},
    bool draft_section = false, bool body_edge = false);
[[nodiscard]] kernel::ViewerReferenceGeometry part_sketch_body_reference_geometry(
    const document::DocumentSession&,const sketcher::Sketch&,const std::string& draft_body_id = {});
[[nodiscard]] kernel::ViewerReferenceGeometry assembly_sketch_body_reference_geometry(
    const assembly::AssemblyDocument&,const sketcher::Sketch&);
[[nodiscard]] kernel::ViewerReferenceGeometry context_sketch_body_reference_geometry(
    const Workspace&,const std::string& top,const assembly::InstancePath& dependent,
    const std::string& source_document);
// A contextual reference is editable only at its exact active source occurrence.
void require_sketch_reference_context(const Workspace&,const std::string& document,
    const sketcher::SketchExternalReference&);
// Explicitly refresh this Sketch from its selected original/body sources, including
// the exact active Part context. Never regenerates a body or Assembly mate.
// Missing identities normally remain broken. A deliberate destination-frame
// edit may opt into removing unusable projections and their dependent relations.
// Identities are never guessed or rebound.
[[nodiscard]] bool refresh_sketch_reference_snapshot(
    const Workspace&,const std::string& document,sketcher::Sketch&,
    bool remove_unresolvable_after_frame_change = false,
    const std::string& draft_body_id = {});
}
