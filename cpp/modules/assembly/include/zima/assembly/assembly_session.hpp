#pragma once

#include <zima/assembly/assembly_document.hpp>
#include <zima/document/file_relocation.hpp>

#include <cstdint>
#include <functional>
#include <vector>
#include <memory>
#include <optional>

namespace zima::assembly {

class AssemblySession {
public:
    explicit AssemblySession(AssemblyDocument document);
    AssemblySession(const AssemblySession&);
    // Private read/calculation snapshot only; never publish over a live Undo session.
    [[nodiscard]] AssemblySession current_state_copy() const;
    AssemblySession& operator=(const AssemblySession&);
    AssemblySession(AssemblySession&&) noexcept = default;
    AssemblySession& operator=(AssemblySession&&) noexcept = default;

    [[nodiscard]] const AssemblyDocument& document() const;
    [[nodiscard]] std::uint64_t revision() const;
    [[nodiscard]] std::uint64_t data_generation() const { return data_generation_; }
    // Source refreshes replace only dependency snapshots. A retained scene may
    // validate those snapshots separately; every other session mutation still
    // invalidates its authored definition, including Undo and camera metadata.
    [[nodiscard]] std::uint64_t authored_generation() const { return data_generation_ - source_refreshes_; }
    // Appearance-only dependency publication changes data, but not the inputs
    // of a parent's geometry packet. All other publications invalidate it.
    [[nodiscard]] std::uint64_t source_geometry_generation() const {
        return data_generation_ - appearance_refreshes_;
    }
    [[nodiscard]] bool is_dirty() const;
    [[nodiscard]] bool can_undo() const;
    [[nodiscard]] bool can_redo() const;
    [[nodiscard]] std::optional<std::uint64_t> history_revision(bool redo) const noexcept {
        const auto& stack=redo?redo_:undo_;
        return stack.empty()?std::nullopt:std::optional<std::uint64_t>{stack.back()->revision};
    }
    std::function<bool(AssemblyDocument&)> commit_interceptor;
    void update_family_evaluated(zima::document::FamilyDocument);
    void replace(AssemblyDocument document);
    void commit(AssemblyDocument document);
    void update_dependency_snapshots(AssemblyDocument document);
    // Display cache update only. Does not create an edit/Undo item or solve mates.
    // The optional flag is for the Workspace source-refresh traversal only:
    // it has changed source styles while retaining all scene inputs.
    void update_source_geometry(AssemblyDocument document, bool geometry_unchanged = false);
    bool undo();
    bool redo();
    // Camera metadata is saved without a modeling Undo item or mate solve.
    void remember_sketch_view(const std::string& id, document::SketchViewState);
    // Append a deferred metadata batch. Owner/session storage must stay stable
    // until the caller applies or discards it on the Workspace owner thread.
    void prepare_native_file_rebase(document::FileRelocationEdits&, const std::filesystem::path& owning_file);
    // A linked Part Save advances the disk checkpoint for every matching
    // revision. Undo restores the authored model, never a previous disk file.
    void advance_frame_checkpoint(const std::string& part, const std::string& before,
                                  const std::string& after);
    // Metadata-only rebase after native file relocation; preserves history,
    // calculated geometry and dirty state. Never invokes the modeling kernel.
    void rebase_native_files(std::span<const document::FileRelocation>, const std::filesystem::path& owning_file);
    void mark_saved();
    void invalidate_superseded_revision(std::uint64_t written) noexcept {
        if (saved_revision_ != written) saved_revision_.reset();
    }

private:
    AssemblySession(const AssemblySession&, bool include_history);
    struct State {
        AssemblyDocument document;
        std::uint64_t revision{};
        bool dependency_state_dirty{};
        bool externally_mutable{};
    };
    using States = std::vector<std::shared_ptr<State>>;
    [[nodiscard]] static States copy_states(const States&);
    bool step(States& from, States& to);
    std::uint64_t data_generation_{};
    std::uint64_t appearance_refreshes_{};
    std::uint64_t source_refreshes_{};
    // Current state is always exclusive. Only inactive history may be shared
    // across session copies; step/rebase detach before making it writable.
    std::shared_ptr<State> current_;
    States undo_;
    States redo_;
    std::uint64_t next_revision_{1};
    std::optional<std::uint64_t> saved_revision_{0};
    std::uint64_t saved_dimension_allocations_{};
    document::SketchViewStates saved_sketch_views_;
};

}  // namespace zima::assembly
