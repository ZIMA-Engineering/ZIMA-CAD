// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/utf16.h — Conversion between UTF-8 and UTF-16.

#include <string>
#include <string_view>

namespace openswx::internal {

// Unpaired surrogates give invalid UTF-8.
[[nodiscard]] std::string ToUtf8(std::u16string_view text);

// The text must be valid UTF-8.
[[nodiscard]] std::u16string ToUtf16(std::string_view text);

}  // namespace openswx::internal
