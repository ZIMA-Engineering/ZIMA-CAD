// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/typed_property.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string_view>
#include <utility>

namespace openswx::internal {

namespace {

PropertyType TypeFromName(std::string_view name) {
  for (const auto text : {"lpstr", "lpwstr", "bstr"})
    if (name == text) return PropertyType::kText;
  for (const auto integer : {"i1", "i2", "i4", "i8", "int", "ui1", "ui2", "ui4",
                             "ui8", "uint"})
    if (name == integer) return PropertyType::kInteger;
  if (name == "r4" || name == "r8") return PropertyType::kFloat;
  if (name == "bool") return PropertyType::kBoolean;
  if (name == "filetime" || name == "date") return PropertyType::kDate;
  return PropertyType::kUnknown;
}

template <typename T>
std::optional<T> ParseNumber(std::string_view text) {
  T value{};
  const auto result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
    return std::nullopt;
  return value;
}

std::optional<bool> ParseBool(std::string_view text) {
  std::string lower(text);
  std::transform(lower.begin(), lower.end(), lower.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  if (lower == "yes" || lower == "true" || lower == "1") return true;
  if (lower == "no" || lower == "false" || lower == "0") return false;
  return std::nullopt;
}

}  // namespace

std::string_view Trim(std::string_view text) {
  constexpr std::string_view kSpace = " \t\r\n";
  const auto first = text.find_first_not_of(kSpace);
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(kSpace) - first + 1);
}

TypedProperty MakeTypedProperty(std::string name, std::string stored_type,
                                std::string raw_value) {
  TypedProperty property;
  property.name = std::move(name);
  property.type = TypeFromName(stored_type);
  property.stored_type = std::move(stored_type);
  property.value = raw_value;
  const std::string_view text = Trim(raw_value);
  if (property.type == PropertyType::kInteger) {
    if (const auto value = ParseNumber<int64_t>(text)) property.value = *value;
  } else if (property.type == PropertyType::kFloat) {
    if (const auto value = ParseNumber<double>(text)) property.value = *value;
  } else if (property.type == PropertyType::kBoolean) {
    if (const auto value = ParseBool(text)) property.value = *value;
  }
  property.raw_value = std::move(raw_value);
  return property;
}

}  // namespace openswx::internal
