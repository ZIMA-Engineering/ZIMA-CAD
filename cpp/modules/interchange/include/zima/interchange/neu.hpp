#pragma once
#include <zima/interchange/step_model.hpp>
#include <zima/interchange/history_recovery.hpp>
namespace zima::interchange {
bool neutral_assembly(const std::filesystem::path& path);
StepImportedPart import_neu_part(document::PartDocument document,
    const std::vector<kernel::BodyResult>& previous, const std::filesystem::path& source,
    std::optional<double> mesh, std::stop_token stop = {}, HistoryRecovery* recovery = nullptr);
StepAssemblyImport import_neu_assembly(const std::filesystem::path& source,
    const std::filesystem::path& directory, const std::map<std::string,std::string>& precision,
    std::optional<double> mesh, std::stop_token stop = {});
}
