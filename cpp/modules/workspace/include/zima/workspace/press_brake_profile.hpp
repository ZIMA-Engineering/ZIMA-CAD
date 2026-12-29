#pragma once
#include <zima/cam/press_brake.hpp>
#include <optional>
namespace zima::document { class PartDocument; }
namespace zima::workspace {
// Accept the complete source Body or reject it. A modified Profile with
// downstream cuts must not silently be treated as its uncut precursor.
[[nodiscard]] std::optional<cam::brake::Strip> brake_profile(
    const document::PartDocument& part,const std::string& body_id);
}
