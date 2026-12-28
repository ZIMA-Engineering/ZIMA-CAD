// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/typed_property.h — Conversion of stored property text to typed values.

#include <cstdint>
#include <string>
#include <string_view>

#include "openswx/types.h"

namespace openswx::internal {

// SolidWorks stores the formula of the linked property N as an unnamed property
// with the identifier N + kExpressionIdOffset, in XML and binary files alike.
inline constexpr uint32_t kExpressionIdOffset = 0x01000000;

// Removes surrounding spaces, tabs and line breaks.
[[nodiscard]] std::string_view Trim(std::string_view text);

// Creates a property from its variant type name without the "vt:" prefix and its
// text. The value stays text if raw_value does not fit the type.
[[nodiscard]] TypedProperty MakeTypedProperty(std::string name,
                                              std::string stored_type,
                                              std::string raw_value);

}  // namespace openswx::internal
