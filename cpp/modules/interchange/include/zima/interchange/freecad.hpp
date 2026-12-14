#pragma once
#include <zima/interchange/step_model.hpp>
#include <zima/interchange/history_recovery.hpp>
namespace zima::interchange {
StepImportedPart import_freecad_part(document::PartDocument document,
    const std::vector<kernel::BodyResult>& previous, const std::filesystem::path& source,
    std::optional<double> mesh, std::stop_token stop = {}, HistoryRecovery* recovery = nullptr);
}
