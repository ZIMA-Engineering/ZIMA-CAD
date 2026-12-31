#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/symbols/definition.hpp>
#include <atomic>
#include <map>
#include <set>

namespace zima::workspace {

class DocumentSave;
struct SavedPartAnalysis {
    document::PartDocument document;
    std::vector<kernel::BodyResult> boundaries;
};
struct SavedAssemblyAnalysis {
    assembly::AssemblyDocument document;
    std::map<std::string,assembly::AssemblyDocument> family;
};

// Created only by a successful write; complete it on the Workspace owner thread.
class SavedDocument {
    friend class DocumentSave;
    friend DocumentSave prepare_document_save(const Workspace&, const std::string&, const std::filesystem::path&);
    friend bool complete_document_save(Workspace&, const SavedDocument&);
    std::string id_;
    std::shared_ptr<const int> runtime_identity_;
    std::filesystem::path original_path_, target_;
    std::size_t kind_{};
    std::uint64_t revision_{}, generation_{}, allocations_{};
    std::string frame_owner_, frame_before_, frame_after_;
    document::NativeCalculatedCachePtr native_cache_;
    std::vector<std::shared_ptr<const SavedDocument>> sources_;
    std::variant<std::monostate,SavedPartAnalysis,SavedAssemblyAnalysis> analysis_;
    struct Publication;
    SavedDocument() = default;
};

// Owns an immutable snapshot. write() integrates physical properties on private
// native data; it needs no live Workspace, Qt or event loop.
class DocumentSave {
public:
    // A counter belongs to one execution, never to the reusable plan.
    [[nodiscard]] SavedDocument write(std::atomic_size_t* written = nullptr) const;
    // Inspect the exact, immutable plan before publishing any source.
    template<class Check>
    [[nodiscard]] bool allows_targets(const Check& check) const {
        std::set<const DocumentSave*> seen;
        const auto visit=[&](auto& self,const DocumentSave& plan)->bool {
            if(!seen.insert(&plan).second)return true;
            if(!check(plan.receipt_.target_))return false;
            for(const auto& source:plan.sources_)if(!self(self,*source))return false;
            return true;
        };
        return visit(visit,*this);
    }
private:
    friend DocumentSave prepare_document_save(const Workspace&, const std::string&,
                                              const std::filesystem::path&);
    struct Preparation;
    static DocumentSave prepare(const Workspace&,const std::string&,const std::filesystem::path&,Preparation&);
    using Writes=std::map<const DocumentSave*,std::shared_ptr<const SavedDocument>>;
    SavedDocument write_once(Writes&,std::atomic_size_t*) const;
    struct Part {
        document::PartDocument document;
        std::vector<kernel::BodyResult> boundaries;
        document::NativeCalculatedCachePtr native_cache;
    };
    std::variant<Part, assembly::AssemblyDocument, drawing::DrawingDocument, symbols::Definition> snapshot_;
    SavedDocument receipt_;
    std::vector<std::shared_ptr<const DocumentSave>> sources_;
    std::shared_ptr<const Workspace> context_;
};

[[nodiscard]] DocumentSave prepare_document_save(const Workspace& workspace,
    const std::string& document_id, const std::filesystem::path& target);
// Normal Save is a no-op for an unchanged document whose native destination
// still exists. Save As deliberately uses prepare_document_save() directly.
[[nodiscard]] std::optional<DocumentSave> prepare_document_save_if_needed(
    const Workspace& workspace, const std::string& document_id,
    const std::filesystem::path& target);
// False if the document was closed or retargeted while writing. Never calculates
// geometry or changes active/displayed document. Newer edits remain dirty.
[[nodiscard]] bool complete_document_save(Workspace& workspace, const SavedDocument& saved);

// Uses tracked model edits and whether the native destination exists. No OCCT.
[[nodiscard]] bool document_needs_save(const Workspace&, const std::string& document_id);
enum class CloseDocumentResult { Closed, NotOpen, UnsavedChanges };
[[nodiscard]] CloseDocumentResult close_document(Workspace&, const std::string& document_id,
    bool discard = false, const DocumentRelease& release = {});

enum class HistoryDirection { Undo, Redo };
[[nodiscard]] bool can_step_document_history(const Workspace& workspace,
    const std::string& document_id, HistoryDirection direction);
[[nodiscard]] bool step_document_history(Workspace& workspace,
    const std::string& document_id, HistoryDirection direction);

} // namespace zima::workspace
