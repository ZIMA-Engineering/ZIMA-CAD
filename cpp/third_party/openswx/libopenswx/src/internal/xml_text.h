// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/xml_text.h — Checks and escaping for text written to XML streams.

#include <string>
#include <string_view>

namespace openswx::internal {

// Converts ASCII and Latin-1 letters to lower case.
[[nodiscard]] std::string FoldCase(std::string_view text);

// Returns true for valid UTF-8 without characters that XML 1.0 excludes.
[[nodiscard]] bool IsXmlText(std::string_view text);

// Escapes text in the same way as SolidWorks.
[[nodiscard]] std::string EscapeXmlText(std::string_view text);
[[nodiscard]] std::string EscapeXmlAttribute(std::string_view text);

}  // namespace openswx::internal
