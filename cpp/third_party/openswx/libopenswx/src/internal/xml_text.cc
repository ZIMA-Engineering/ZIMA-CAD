// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/xml_text.h"

#include <cstddef>
#include <cstdint>

namespace openswx::internal {

namespace {

std::string Escape(std::string_view text, bool attribute) {
  std::string escaped;
  for (const char c : text) {
    if (c == '&')
      escaped += "&amp;";
    else if (c == '<')
      escaped += "&lt;";
    else if (c == '>')
      escaped += "&gt;";
    else if (c == '"' && attribute)
      escaped += "&quot;";
    else if (c == '\t' && attribute)
      escaped += "&#x9;";
    else if (c == '\n' && attribute)
      escaped += "&#xA;";
    else
      escaped += c;
  }
  return escaped;
}

}  // namespace

std::string FoldCase(std::string_view text) {
  std::string folded(text);
  for (std::size_t i = 0; i < folded.size(); ++i) {
    const auto byte = static_cast<uint8_t>(folded[i]);
    const bool latin1 = i > 0 && static_cast<uint8_t>(folded[i - 1]) == 0xC3 &&
                        byte >= 0x80 && byte <= 0x9E && byte != 0x97;
    if ((byte >= 'A' && byte <= 'Z') || latin1)
      folded[i] = static_cast<char>(byte + 0x20);
  }
  return folded;
}

bool IsXmlText(std::string_view text) {
  for (std::size_t i = 0; i < text.size();) {
    const auto lead = static_cast<uint8_t>(text[i++]);
    if (lead < 0x80) {
      if (lead < 0x20 && lead != '\t' && lead != '\n' && lead != '\r')
        return false;
      continue;
    }
    const int extra = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : 1;
    if (lead < 0xC2 || lead > 0xF4) return false;
    uint32_t code = lead & (0x3Fu >> extra);
    for (int k = 0; k < extra; ++k, ++i) {
      if (i == text.size()) return false;
      const auto next = static_cast<uint8_t>(text[i]);
      if ((next & 0xC0) != 0x80) return false;
      code = code << 6 | (next & 0x3Fu);
    }
    if (extra == 2 && code < 0x800) return false;
    if (extra == 3 && (code < 0x10000 || code > 0x10FFFF)) return false;
    if (code >= 0xD800 && code <= 0xDFFF) return false;
    if (code == 0xFFFE || code == 0xFFFF) return false;
  }
  return true;
}

std::string EscapeXmlText(std::string_view text) { return Escape(text, false); }

std::string EscapeXmlAttribute(std::string_view text) {
  return Escape(text, true);
}

}  // namespace openswx::internal
