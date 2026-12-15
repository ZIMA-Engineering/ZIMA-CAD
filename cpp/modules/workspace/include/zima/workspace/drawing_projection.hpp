#pragma once
#include <zima/workspace/drawing_sources.hpp>
#include <memory>
namespace zima::workspace {
// A short-lived explicit projection/edit session. Source and camera caches
// belong to this session, never to ordinary queries or document activation.
class DrawingProjection {
public:
    struct Source {
        std::string document_id;
        std::filesystem::path path;
        kernel::ViewerMesh mesh;
        std::vector<drawing::BomRow> bom;
        std::vector<drawing::ModelAnnotationSource> annotations;
        std::vector<document::SectionDefinition> sections;
    };
    struct Options {
        bool pending_hatch{};
        bool refresh_markers{};
        bool require_geometry{true};
        bool interactive{};
        // Placement consumes only the calculated viewer packet. It must not
        // load BOM, annotation or Section metadata before confirmation.
        bool placement_only{};
    };
    // Reuse requires unchanged live document generations/identities and exact
    // native dependency bytes. Otherwise sources are read afresh. The donor
    // must outlive this session; nothing is retained across unrelated edits.
    DrawingProjection(const Workspace*,std::filesystem::path drawing_path,
                      const DrawingProjection* previous=nullptr);
    ~DrawingProjection();
    DrawingProjection(const DrawingProjection&)=delete;
    DrawingProjection& operator=(const DrawingProjection&)=delete;
    const Source& source(const drawing::DrawingView&);
    // Reopen resolves sources on the calling thread, then computes camera
    // geometry without retaining the temporary model workspace.
    std::shared_ptr<const Source> shared_source(const drawing::DrawingView&);
    static void refresh_references(drawing::DrawingView&,const Source&);
    // Placement needs only the current mesh bounds; defer BOM and annotations.
    const kernel::ViewerMesh& placement_source(const drawing::DrawingView&);
    void project(drawing::DrawingView&,Options);
    // Retain one source and its camera results, subject to the same input
    // validation. Do not retain the private workspace or the donor pointer.
    [[nodiscard]] std::shared_ptr<DrawingProjection> completed_source(const drawing::DrawingView&) const;
    [[nodiscard]] std::size_t calculated_camera_count() const;
    [[nodiscard]] bool has_prepared_sources() const;
    [[nodiscard]] std::size_t source_load_count() const;
    [[nodiscard]] std::size_t calculated_interactive_camera_count() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
