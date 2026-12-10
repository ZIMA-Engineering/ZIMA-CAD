#pragma once
#include <zima/workspace/workspace.hpp>

namespace zima::assembly { class ReferenceInstanceIndex; }
namespace zima::workspace {
// Draft-only capture of an already selected exact support in Part coordinates.
// It neither calculates nor loads source material. The owning transaction must
// validate dependency edges before publishing the pending definition.
[[nodiscard]] document::ConstructionReference bind_external_placement_reference(
    const Workspace&,const std::string& dependent_document,
    document::ConstructionReference scene_reference,
    kernel::ViewerReferenceGeometry selected_part_geometry);
// Capture just the selected exact source support through an entry-scoped
// occurrence index. The index must describe the current displayed hierarchy;
// callers retire it when that hierarchy/source publication changes. No source
// file is read and no flattened Assembly scene is requested by this operation.
[[nodiscard]] document::ConstructionReference capture_external_placement_reference(
    const Workspace&,const assembly::ReferenceInstanceIndex&,
    document::ConstructionReference scene_reference);
void validate_external_placement_dependencies(const Workspace&,const document::PartDocument&);
// Explicit regeneration only. Missing native sources retain their last packet
// and mark the reference unavailable; a dependency cycle is rejected atomically.
void refresh_external_placement_references(const Workspace&,document::PartDocument&);
} // namespace zima::workspace
