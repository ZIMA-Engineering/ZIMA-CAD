#pragma once
#include <zima/document/part_document.hpp>

namespace zima::workspace {
inline constexpr const char* part_length_inputs[]{"model.box_x","model.box_y","model.box_z","model.stock_length"};

// Additional measurements are read only when requested by the Part program.
// No kernel operation is replayed, and no document or calculation is modified.
[[nodiscard]] std::map<std::string,double> part_relation_values(
    const document::PartDocument&,const std::vector<kernel::BodyResult>&);
}
