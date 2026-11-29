#pragma once
#include <zima/workspace/model_calculation.hpp>
namespace zima::workspace {
// Explicit in-place type conversion. Container/history identities survive;
// downstream references follow the corresponding authored material roles.
[[nodiscard]] bool transform_sheet_feature(Workspace&,const kernel::OcctKernel&,
    const std::string& document_id,const std::string& feature_id);
}
