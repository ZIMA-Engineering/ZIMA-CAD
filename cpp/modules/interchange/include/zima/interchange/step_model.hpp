#pragma once
#include <zima/document/part_document.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <stdexcept>
#include <zima/kernel/step_import_progress.hpp>
#include <stop_token>
namespace zima::interchange {
class StepProductError : public std::runtime_error {
public:
    enum class Code { EmptyGeometry, CalculationRequired };
    StepProductError(Code code,const char* message):std::runtime_error(message),code(code){}
    Code code;
};
struct HistoryRecovery;
struct StepImportedPart {
    document::PartDocument document;
    std::vector<kernel::BodyResult> calculated;
    std::filesystem::path path;
};
struct StepImportedAssembly {
    assembly::AssemblyDocument document;
    std::filesystem::path path;
};
struct StepSkippedPart {
    std::string definition_id;
    std::string name;
    std::string reason;
    std::size_t occurrences{};
};
struct StepAssemblyImport {
    std::vector<StepImportedPart> parts;
    std::vector<StepImportedAssembly> assemblies; // dependencies before owners
    std::vector<StepSkippedPart> skipped_parts;
    std::size_t root_index{};
    assembly::PartOccurrence root_occurrence;
};
// Explicit import transactions. No files or open documents are mutated here.
StepImportedPart import_step_part(document::PartDocument document,
    const std::vector<kernel::BodyResult>& previous, const std::filesystem::path& source, std::optional<double> mesh_deflection = {}, bool allow_invalid_geometry = false,
    std::stop_token stop = {}, const std::filesystem::path& original_source = {},
    HistoryRecovery* inferred_history = nullptr, kernel::StepImportProgress* progress = nullptr);
StepAssemblyImport import_step_assembly(const std::filesystem::path& source,
    const std::filesystem::path& directory, const std::map<std::string,std::string>& precision, std::optional<double> mesh_deflection = {}, bool allow_invalid_geometry = false,
    std::stop_token stop = {}, const std::filesystem::path& original_source = {},
    kernel::StepImportProgress* progress = nullptr);
kernel::StepProduct step_product(const document::PartDocument& document,
    const std::vector<kernel::BodyResult>& calculated);
kernel::StepProduct step_product(const assembly::AssemblyDocument& document,
    bool include_skeletons = true);
}
