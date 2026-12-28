#pragma once
#include <zima/interchange/step_model.hpp>

namespace zima::interchange {
StepImportedPart import_solidworks_part(document::PartDocument,
    const std::vector<kernel::BodyResult>& previous,const std::filesystem::path& source,
    std::optional<double> mesh,std::stop_token,HistoryRecovery*);
StepAssemblyImport import_solidworks_assembly(const std::filesystem::path& source,
    const std::filesystem::path& directory,const std::map<std::string,std::string>& precision,
    std::optional<double> mesh,std::stop_token);
}
