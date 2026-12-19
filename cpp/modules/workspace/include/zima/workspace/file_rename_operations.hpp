#pragma once
#include <zima/workspace/workspace.hpp>
#include <functional>

namespace zima::workspace {
struct FileRenameError : std::runtime_error {
    std::string code;
    FileRenameError(std::string code, const char* text) : std::runtime_error(text), code(std::move(code)) {}
};
struct FileRenameResult {
    std::string document_id;
    std::filesystem::path from, to;
    bool changed{};
    std::vector<std::filesystem::path> updated_files, recovery_paths;
    std::filesystem::path failed_path;
    std::string code, message;
    [[nodiscard]] bool ok() const { return code.empty(); }
};
struct RenamePath {
    std::filesystem::path from, to;
};
struct BatchRenameRequest {
    std::filesystem::path root;
    std::vector<RenamePath> files;
    // Called on the worker during staging and again immediately before publication.
    std::function<bool(const std::filesystem::path&)> writable;
};
// Captures only open-document tokens and paths, never copies their body caches.
class FileRenameJob {
public:
    FileRenameJob(FileRenameJob&&) noexcept;
    FileRenameJob& operator=(FileRenameJob&&) noexcept;
    ~FileRenameJob();
    // Private native snapshots; may run on a worker without accessing Workspace.
    void stage();
    // Read-only project scan. No scratch directories or backups until OK.
    void inspect();
    [[nodiscard]] std::vector<RenamePath> preview() const;
    // Owner thread. Validate again, publish files, then apply metadata without allocation.
    [[nodiscard]] FileRenameResult commit(Workspace&);
private:
    void prepare_files(bool preview_only);
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit FileRenameJob(std::unique_ptr<Impl>);
    friend FileRenameJob prepare_batch_file_rename(const Workspace&, BatchRenameRequest);
    friend FileRenameJob prepare_document_file_rename(
        const Workspace&, const std::string&, const std::string&, const std::filesystem::path&, const std::function<std::string(const std::string&)>&);
};
[[nodiscard]] FileRenameJob prepare_batch_file_rename(const Workspace&, BatchRenameRequest);
[[nodiscard]] FileRenameJob prepare_document_file_rename(
    const Workspace&, const std::string& document_id, const std::string& filename,
    const std::filesystem::path& working_directory,
    const std::function<std::string(const std::string&)>& normalize_name = {});
} // namespace zima::workspace
