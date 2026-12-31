#pragma once

#include <zima/assembly/assembly_document.hpp>
#include <zima/assembly/assembly_session.hpp>
#include <zima/document/document_session.hpp>
#include <zima/document/file_relocation.hpp>
#include <zima/drawing/drawing_document.hpp>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <stdexcept>
#include <variant>
#include <vector>

namespace zima::document { class NativeReadCapture; }
namespace zima::workspace {

class PreparedNativeDocument;

struct PartState {
    zima::document::DocumentSession session;
    std::filesystem::path path;
    mutable std::optional<zima::kernel::BodySnapshot> source_geometry;
    mutable std::uint64_t source_generation{};
    struct NativeSourceCheckpoint {
        std::filesystem::path path;
        std::filesystem::file_time_type modified;
        std::uint64_t generation{},dimension_allocations{};
    };
    // Runtime identity distinguishes closing/reopening the same native document.
    std::shared_ptr<const int> runtime_identity=std::make_shared<const int>(0);
    bool background_import_source{};
    bool native_drawing_template{};
    // Identifies a Symbol carrier. Editable metadata lives in its Undo session
    // and is persisted exclusively through the native SYMZ writer.
    std::optional<std::string> symbol_definition;
    // Promoting a hydrated source to a tab transfers ownership, not its inputs.
    // An untouched tab may transfer the same packet back on close.
    std::optional<NativeSourceCheckpoint> native_source_checkpoint;
    // Only revisions authored together with the owning frame may be rebuilt
    // again before Save. Ordinary Part edits retain the existing write guard.
    struct FrameEdits {
        std::string owner, disk_stamp;
        std::vector<std::uint64_t> revisions;
    };
    std::optional<FrameEdits> frame_edits;
    bool generated_revision() const {
        return frame_edits && std::ranges::find(frame_edits->revisions,session.revision())!=frame_edits->revisions.end();
    }
};

struct AssemblyState {
    zima::assembly::AssemblySession session;
    std::filesystem::path path;
    std::shared_ptr<const int> runtime_identity=std::make_shared<const int>(0);
    bool background_import_source{};
    struct NativeSourceCheckpoint {
        std::filesystem::path path;
        std::filesystem::file_time_type modified;
        std::uint64_t generation{},dimension_allocations{};
    };
    std::optional<NativeSourceCheckpoint> native_source_checkpoint;
    // Runtime coordination for one source-Part appearance edit issued from
    // this Assembly. All authored appearance remains in ordinary native Parts.
    struct SourceAppearanceHistory {
        struct Source {
            std::string id;
            std::shared_ptr<const int> identity;
            std::uint64_t before{},after{};
        };
        std::uint64_t before{},after{};
        std::vector<Source> sources;
    };
    std::vector<SourceAppearanceHistory> source_appearance_history;
    // Last successful explicit update only. These are shared handles to the
    // published sources, never a second set of meshes or native file data.
    struct CalculatedBranches;
    std::shared_ptr<const CalculatedBranches> calculated_branches;
};

class DrawingState {
public:
    DrawingState(zima::drawing::DrawingDocument document, std::filesystem::path file = {});
    [[nodiscard]] const zima::drawing::DrawingDocument& document() const { return current_->document; }
    DrawingState(const DrawingState&);
    DrawingState& operator=(const DrawingState&);
    DrawingState(DrawingState&&) noexcept = default;
    DrawingState& operator=(DrawingState&&) noexcept = default;
    void commit(zima::drawing::DrawingDocument document);
    [[nodiscard]] std::uint64_t revision() const { return current_->revision; }
    [[nodiscard]] std::uint64_t data_generation() const { return generation_; }
    [[nodiscard]] bool is_dirty() const;
    [[nodiscard]] bool can_undo() const { return !undo_.empty(); }
    [[nodiscard]] bool can_redo() const { return !redo_.empty(); }
    bool undo();
    bool redo();
    // Append a deferred metadata batch. Owner/session storage must stay stable
    // until the caller applies or discards it on the Workspace owner thread.
    void prepare_native_file_rebase(document::FileRelocationEdits&);
    // Metadata-only rebase after native file relocation; preserves history,
    // calculated geometry and dirty state. Never invokes the modeling kernel.
    void rebase_native_files(std::span<const document::FileRelocation>);
    void mark_saved();
    void invalidate_superseded_revision(std::uint64_t written) noexcept {
        if (saved_revision_ != written) saved_revision_.reset();
    }
    std::filesystem::path path;
    std::shared_ptr<const int> runtime_identity=std::make_shared<const int>(0);
private:
    struct State { drawing::DrawingDocument document; std::uint64_t revision{}; };
    using States=std::vector<std::unique_ptr<State>>;
    [[nodiscard]] static States copy_states(const States&);
    std::unique_ptr<State> current_;
    States undo_,redo_;
    std::uint64_t generation_{},next_revision_{1};
    std::optional<std::uint64_t> saved_revision_{0};
    std::uint64_t saved_allocations_{};
    bool step(States& from,States& to);
};

using DocumentState = std::variant<PartState, AssemblyState, DrawingState>;
using DocumentRelease = std::function<void(DocumentState&&)>;

struct OccurrenceAddress {
    std::string owner_assembly_document_id;
    std::string occurrence_id;
    std::string source_document_id;
    zima::assembly::ComponentSourceKind source_kind;
    zima::assembly::InstancePath instance_path;
    bool skeleton{}; // Runtime classification of this exact occurrence.
};

// Resolve persisted occurrence identity against an optional, privately prepared
// source Assembly. This does not calculate geometry or placements.
[[nodiscard]] std::optional<OccurrenceAddress> resolve_document_occurrence(
    const assembly::AssemblyDocument&, const assembly::InstancePath&,
    const assembly::AssemblyDocument* source_override = nullptr);

class Workspace {
public:
    Workspace() = default;
    Workspace(const Workspace&);
    Workspace& operator=(const Workspace&);
    Workspace(Workspace&&) noexcept = default;
    Workspace& operator=(Workspace&&) noexcept;
    // Explicit editor peer. Ordinary copies are still isolated transactions.
    [[nodiscard]] Workspace editor_view() const;
    // The desktop host reserves writable native paths across processes.
    std::function<void(const std::filesystem::path&)> file_reservation;
    void reserve_file(const std::filesystem::path& path) const {
        if(file_reservation && !path.empty())file_reservation(path);
    }
    // Empty result means writable. Installed by the host from its source policy.
    std::function<std::string(const std::filesystem::path&)> part_write_error;
    bool part_read_only(const std::string& id) const;
    void require_part_write(const std::string& id,const std::filesystem::path& target={}) const;

    // Internal recursion guard for an explicitly committed family transaction.
    bool family_transaction_active{};
    // Pending source edits authored from a Drawing; runtime save coordination.
    using DrawingEdits = std::map<std::string,std::set<std::string>>;
    DrawingEdits& drawing_edited_sources() { return models().drawing_edits; }
    const DrawingEdits& drawing_edited_sources() const { return models().drawing_edits; }
    void add_part(
        zima::document::PartDocument document,
        std::vector<zima::kernel::BodyResult> calculated_boundaries = {},
        std::filesystem::path path = {},
        zima::document::NativeCalculatedCachePtr native_cache = {});
    // Promote an already hydrated, unchanged ordinary native Part into an
    // editable tab. False leaves the workspace unchanged and requires a read.
    [[nodiscard]] bool open_cached_part_source(
        const std::filesystem::path&, const std::string& document_id);
    [[nodiscard]] bool open_cached_assembly_source(
        const std::filesystem::path&, const std::string& document_id);
    // Borrow an unchanged hydrated native definition for dependency inspection.
    // Does not open a tab. Invalidated by any workspace/source-cache mutation.
    // Family variants and changed/missing files use the ordinary read path.
    [[nodiscard]] const document::PartDocument* cached_part_source_document(
        const std::filesystem::path&, const std::string& document_id) const;
    [[nodiscard]] const document::DocumentSession* cached_part_source_session(
        const std::filesystem::path&, const std::string& document_id) const;
    [[nodiscard]] const assembly::AssemblyDocument* cached_assembly_source_document(
        const std::filesystem::path&, const std::string& document_id) const;
    void add_assembly(
        zima::assembly::AssemblyDocument document,
        std::filesystem::path path = {});
    void add_drawing(
        zima::drawing::DrawingDocument document,
        std::filesystem::path path = {});
    // Save independent copies from the current in-memory state. Does not
    // retarget/mark saved/activate the original documents or calculate OCCT.
    [[nodiscard]] std::vector<std::filesystem::path> save_copy(
        const std::string& document_id, const std::filesystem::path& target,
        const std::filesystem::path& drawing_search_directory = {},
        bool overwrite_library = false) const;
    // A desktop host may retire a large, already detached document away from
    // its owner/UI thread. The callback receives the complete state after it
    // has ceased to be addressable from this Workspace. With no callback the
    // established synchronous destruction contract is retained.
    [[nodiscard]] bool remove(const std::string& document_id,
        const DocumentRelease& release = {});

    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] DocumentState* find(const std::string& document_id);
    [[nodiscard]] const DocumentState* find(const std::string& document_id) const;
    [[nodiscard]] const std::string& active_document_id() const;
    [[nodiscard]] const std::string& displayed_document_id() const;
    // Exact runtime editing occurrence inside the displayed top-level Assembly.
    // Source IDs alone cannot distinguish repeated instances. Not file data.
    [[nodiscard]] const std::string& active_occurrence_path() const;

    void activate(const std::string& document_id);
    // Share already calculated source data; never calculate OCCT or solve mates.
    void refresh_source_geometry();
    void display_top_level(const std::string& document_id);

    [[nodiscard]] PartState* open_part(const std::string& document_id);
    [[nodiscard]] const PartState* open_part(const std::string& document_id) const;
    [[nodiscard]] AssemblyState* open_assembly(const std::string& document_id);
    [[nodiscard]] const AssemblyState* open_assembly(const std::string& document_id) const;
    [[nodiscard]] DrawingState* open_drawing(const std::string& document_id);
    [[nodiscard]] const DrawingState* open_drawing(const std::string& document_id) const;
    [[nodiscard]] std::optional<std::string> document_id_for_path(
        const std::filesystem::path& path) const;
    [[nodiscard]] zima::kernel::ViewerMesh authoritative_viewer_mesh(
        const std::string& document_id) const;
    [[nodiscard]] const std::vector<DocumentState>& documents() const;
    [[nodiscard]] std::vector<DocumentState>& documents();
    [[nodiscard]] std::optional<OccurrenceAddress> resolve_occurrence(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path) const;
    // Presentation from the current open/native source graph prepared by
    // refresh_source_geometry(). Never opens a document or calculates a body.
    [[nodiscard]] std::optional<kernel::Appearance> occurrence_appearance(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path) const;
    // Appearance-only local-to-scene frame, including baked derived copies.
    // Reads native definitions; does not solve placement or calculate geometry.
    [[nodiscard]] std::optional<kernel::ModelEnvelope> occurrence_appearance_frame(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path) const;
    // Explicit Open only: resolves relative paths through unopened source assemblies.
    // Reads saved documents without activating them or regenerating dependencies.
    [[nodiscard]] std::optional<std::filesystem::path> occurrence_source_file(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path) const;
    // Resolve read-only derived occurrences to their editable source using
    // persisted snapshots, including copies inside nested assemblies.
    [[nodiscard]] zima::assembly::InstancePath derived_source_path(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path) const;
    [[nodiscard]] std::optional<OccurrenceAddress> activate_occurrence(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path);
    [[nodiscard]] zima::kernel::Vec3 occurrence_point_to_scene(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path,
        const zima::kernel::Vec3& local_point) const;
    // The same persisted frames as occurrence_point_to_scene, root first.
    // This read-only query never solves mates or calculates geometry.
    [[nodiscard]] std::vector<kernel::KernelRigidPlacement> occurrence_placements(
        const std::string& top,const assembly::InstancePath&) const;
    [[nodiscard]] zima::kernel::Vec3 occurrence_point_from_scene(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path,
        const zima::kernel::Vec3& scene_point) const;
    [[nodiscard]] zima::kernel::Vec3 occurrence_direction_to_scene(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path,
        const zima::kernel::Vec3& local_direction) const;
    [[nodiscard]] zima::kernel::Vec3 occurrence_direction_from_scene(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path,
        const zima::kernel::Vec3& scene_direction) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry
    authoritative_external_reference_geometry(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& dependent_instance_path,
        const std::string& source_document_id) const;
    [[nodiscard]] bool refresh_context_external_references(
        zima::document::PartDocument& document) const;
    void synchronize_external_sketch_dependencies();
    struct SceneOverrideOffset { std::size_t first_vertex{},first_triangle{}; };
    [[nodiscard]] zima::kernel::ViewerMesh build_scene_with_part_override(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path,
        zima::kernel::BodyResult calculated_source,SceneOverrideOffset* offset=nullptr) const;
    [[nodiscard]] zima::kernel::ViewerMesh build_scene_with_assembly_override(
        const std::string& top_assembly_document_id,
        const zima::assembly::InstancePath& instance_path,
        const zima::assembly::AssemblyDocument& calculated_source) const;
    [[nodiscard]] std::string insert_open_part(
        const std::string& assembly_document_id,
        const std::string& part_document_id,
        std::string occurrence_name);
    [[nodiscard]] std::string insert_open_assembly(
        const std::string& owner_assembly_document_id,
        const std::string& source_assembly_document_id,
        std::string occurrence_name);
    void calculate_assembly_cuts(zima::assembly::AssemblyDocument& document) const;
    // Explicit calculation on a private candidate. Reuses the same current
    // dependency calculation as Regenerate, before the root Assembly cuts.
    // Does not publish a partial update into the live Assembly session.
    [[nodiscard]] zima::assembly::AssemblyDocument prepare_assembly_calculation(
        const std::string& assembly_document_id) const;
    // Private current source snapshot for reference-only authoring. Shares
    // immutable calculated packets, never copies Undo history, solves mates,
    // calculates material or publishes a source refresh to the live sessions.
    [[nodiscard]] zima::assembly::AssemblyDocument prepare_assembly_reference_input(
        const std::string& assembly_document_id) const;
    void regenerate_assembly_from_open_dependencies(
        const std::string& assembly_document_id);
    // Private current source states for Drawing preparation. Reuse closed
    // sources only after checking their captured native bytes, never mtime alone.
    [[nodiscard]] Workspace snapshot_drawing_sources() const;
    // Keep the normal Assembly refresh cache and current native sources,
    // without copying Drawing tabs or any model's Undo/Redo history.
    [[nodiscard]] Workspace snapshot_assembly_save_sources() const;

private:
    [[nodiscard]] Workspace snapshot_model_sources(bool require_native_reads) const;
    friend std::string insert_native_document(Workspace&, PreparedNativeDocument);
    struct NativeAssemblyCache {
        std::filesystem::file_time_type modified;
        std::optional<std::uint64_t> source_generation;
        zima::assembly::AssemblyDocument document;
        std::optional<kernel::BodySnapshot> source_geometry;
        std::vector<assembly::OccurrenceSnapshot> source_occurrences;
        std::shared_ptr<const zima::document::NativeReadCapture> native_reads;
    };
    struct NativePartCache {
        std::filesystem::file_time_type modified;
        std::optional<std::uint64_t> source_generation;
        PartState part;
        std::shared_ptr<const zima::document::NativeReadCapture> native_reads;
    };
    using NativeSourceKey = std::pair<std::filesystem::path,std::string>;
    struct Models {
        std::vector<DocumentState> documents;
        std::map<NativeSourceKey,NativePartCache> parts;
        std::map<NativeSourceKey,NativeAssemblyCache> assemblies;
        DrawingEdits drawing_edits;
    };
    std::shared_ptr<Models> models_ = std::make_shared<Models>();
    Models& models() { return *models_; }
    const Models& models() const { return *models_; }
    std::string active_document_id_;
    std::string displayed_document_id_;
    std::string active_occurrence_path_;
    [[nodiscard]] static const std::string& id_of(const DocumentState& state);
    [[nodiscard]] bool assembly_reaches(
        const std::string& start_document_id,
        const std::string& target_document_id) const;
    struct AssemblyCalculationSources;
    [[nodiscard]] zima::assembly::AssemblyDocument refreshed_assembly(
        const std::string& assembly_document_id,
        std::vector<std::string>& recursion_stack,
        AssemblyCalculationSources& sources,
        const std::filesystem::path& source_path = {}) const;
};

}  // namespace zima::workspace
