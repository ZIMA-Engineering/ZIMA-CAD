#pragma once
#include <zima/workspace/import_operations.hpp>
#include <zima/workspace/native_documents.hpp>

namespace zima::workspace {
struct AssemblyImportOptions {
    PartImportOptions geometry;
    // Empty output_directory writes collision-free source-prefixed files directly
    // in working_directory. An explicit output_directory reserves a new directory.
    std::filesystem::path output_directory, working_directory;
    std::optional<NativeTemplateSettings> templates;
    // Omit only the imported STEP document root. Preserve nested products.
    bool insert_components_directly{};
};
struct AssemblyImportReport {
    std::filesystem::path directory;
    std::string occurrence_id, source_document_id, sketch_id;
    std::vector<std::string> part_ids, assembly_ids;
    std::vector<std::string> occurrence_ids;
    std::vector<std::filesystem::path> files;
    std::vector<interchange::StepSkippedPart> skipped_step_parts;
    interchange::DxfImportResult dxf;
};
// Creates native source files in the destination directory, then inserts one
// occurrence (or the imported root's immediate children) into the owner.
// Failure removes only this operation's
// files. The runner completes synchronously and never accesses the live Workspace.
[[nodiscard]] AssemblyImportReport import_assembly(Workspace&, const std::string& owner,
    const std::filesystem::path& source, const AssemblyImportOptions& = {},
    const std::function<void(std::function<void()>)>& runner = {});
}
