#pragma once
#include <zima/workspace/body_operations.hpp>

namespace zima::workspace {
struct RenderEdit {
    std::string document_id,object_id;
    std::optional<BodyGraphEdit> part;
    std::uint64_t generation{};
    std::weak_ptr<const int> runtime;
};
// Shared dialog adapter: Assemblies persist RenderScene, Parts retain BodyHistory.
[[nodiscard]] RenderEdit prepare_render_edit(const Workspace&,const std::string& document_id,const std::string& render_id={});
[[nodiscard]] const document::RenderDefinition* render_definition(const Workspace&,const std::string& document_id,const std::string& render_id);
[[nodiscard]] std::optional<document::BodyHistory> render_body_value(const Workspace&,const std::string& document_id,const std::string& render_id);
[[nodiscard]] std::vector<std::string> render_source_candidates(const Workspace&,const RenderEdit&);
[[nodiscard]] kernel::ViewerMesh assembly_render_mesh(const Workspace&,const std::string& document_id,const document::RenderDefinition&);
[[nodiscard]] kernel::ViewerReferenceGeometry render_placement_geometry(const Workspace&,const RenderEdit&);
[[nodiscard]] bool commit_render(Workspace&,const RenderEdit&,document::BodyHistory);
[[nodiscard]] bool commit_render_object(Workspace&,const RenderEdit&,document::RenderObject);
[[nodiscard]] bool erase_render_object(Workspace&,const RenderEdit&,const std::string& object_id);
[[nodiscard]] bool erase_assembly_render(Workspace&,const RenderEdit&);
[[nodiscard]] BodyGraphEdit prepare_render_edit(const document::PartDocument&,const std::string& body_id={});
[[nodiscard]] std::vector<std::string> render_source_candidates(const document::DocumentSession&,const BodyGraphEdit&);
[[nodiscard]] std::vector<std::pair<std::string,kernel::BodySnapshot>> read_render_sources(const document::DocumentSession&,const std::string& body_id);
[[nodiscard]] kernel::ViewerReferenceGeometry render_placement_geometry(const document::DocumentSession&,const std::string& body_id);
[[nodiscard]] const document::RenderObject* find_render_object(const document::PartDocument&,
    const std::string& body_id,const std::string& object_id);
// Metadata-only transactions. Unchanged OK does not calculate or add Undo.
[[nodiscard]] bool commit_render(Workspace&,const BodyGraphEdit&,document::BodyHistory);
[[nodiscard]] bool commit_render_object(Workspace&,const BodyGraphEdit&,document::RenderObject);
[[nodiscard]] bool erase_render_object(Workspace&,const BodyGraphEdit&,const std::string& object_id);
[[nodiscard]] bool commit_render_images(Workspace&,const std::string& document_id,
    const std::string& body_id,std::vector<document::RenderImage>);
} // namespace zima::workspace
