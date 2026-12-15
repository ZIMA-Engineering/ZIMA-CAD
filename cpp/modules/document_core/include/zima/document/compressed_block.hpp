#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace zima::document {
// Independent checksummed Zstandard frames in the native text envelope.
inline constexpr std::size_t native_block_size=4*1024*1024;
[[nodiscard]] std::string encode_native_block(std::string_view bytes);
[[nodiscard]] std::string decode_native_block(std::string_view encoded,std::size_t bytes);
}
