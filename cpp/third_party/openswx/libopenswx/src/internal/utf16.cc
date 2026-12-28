// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/utf16.h"

#include <cstddef>
#include <cstdint>

namespace openswx::internal {

std::string ToUtf8(std::u16string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    uint32_t code = text[i];
    if (code >= 0xD800 && code < 0xDC00 && i + 1 < text.size() &&
        text[i + 1] >= 0xDC00 && text[i + 1] < 0xE000)
      code = 0x10000 + ((code - 0xD800) << 10) + (text[++i] - 0xDC00u);
    if (code < 0x80) {
      out += static_cast<char>(code);
      continue;
    }
    const int extra = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
    out +=
        static_cast<char>((0xFF00 >> (extra + 1) & 0xFF) | code >> (6 * extra));
    for (int k = extra - 1; k >= 0; --k)
      out += static_cast<char>(0x80 | (code >> (6 * k) & 0x3F));
  }
  return out;
}

std::u16string ToUtf16(std::string_view text) {
  std::u16string out;
  for (std::size_t i = 0; i < text.size();) {
    const auto lead = static_cast<uint8_t>(text[i++]);
    const int extra = lead >= 0xF0   ? 3
                      : lead >= 0xE0 ? 2
                      : lead >= 0xC0 ? 1
                                     : 0;
    uint32_t code = extra ? lead & (0x3Fu >> extra) : lead;
    for (int k = 0; k < extra; ++k)
      code = code << 6 | (static_cast<uint8_t>(text[i++]) & 0x3Fu);
    if (code >= 0x10000) {
      out += static_cast<char16_t>(0xD800 + ((code - 0x10000) >> 10));
      code = 0xDC00 + ((code - 0x10000) & 0x3FF);
    }
    out += static_cast<char16_t>(code);
  }
  return out;
}

}  // namespace openswx::internal
