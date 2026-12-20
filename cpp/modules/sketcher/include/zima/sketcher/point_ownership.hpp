#pragma once

#include <zima/sketcher/sketch.hpp>
#include <algorithm>
#include <set>
#include <string>

namespace zima::sketcher {

[[nodiscard]] inline std::set<std::string> externally_linked_point_ids(const Sketch& sketch) {
    std::set<std::string> result;
    for (const auto& block : sketch.import_blocks) {
        if (!block.source_path.starts_with("external-reference:")) continue;
        result.insert(block.point_ids.begin(), block.point_ids.end());
    }
    for(const auto& spline:sketch.bsplines) {
        if(spline.equation || sketch.find_offset(spline.id) || std::ranges::any_of(sketch.curve_trims,[&](const auto& trim){return trim.id==spline.id;}))
            result.insert(spline.control_point_ids.begin(),spline.control_point_ids.end());
    }
    return result;
}

} // namespace zima::sketcher
