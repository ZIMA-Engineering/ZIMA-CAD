#pragma once
#include <string_view>

namespace zima::kernel::figure {
inline constexpr std::string_view glbPrefix = "data:model/gltf-binary;base64,";
inline constexpr std::string_view materialPrefix = "figure:material:";
inline bool display_only(std::string_view key) { return key.starts_with(materialPrefix); }
}
