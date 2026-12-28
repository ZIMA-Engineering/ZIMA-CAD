// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/oleps_reader.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "internal/byte_reader.h"
#include "internal/typed_property.h"

namespace openswx::internal {

namespace {

using Bytes = std::span<const uint8_t>;
using FormatId = std::array<uint8_t, 16>;

// {D5CDD505-2E9C-101B-9397-08002B2CF9AE}
constexpr FormatId kUserDefinedProperties = {
    0x05, 0xD5, 0xCD, 0xD5, 0x9C, 0x2E, 0x1B, 0x10,
    0x93, 0x97, 0x08, 0x00, 0x2B, 0x2C, 0xF9, 0xAE};
// {F29F85E0-4FF9-1068-AB91-08002B27B3D9}
constexpr FormatId kSummaryInformation = {
    0xE0, 0x85, 0x9F, 0xF2, 0xF9, 0x4F, 0x68, 0x10,
    0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9};

constexpr std::size_t kHeaderSize = 28;
constexpr std::size_t kSectionEntrySize = 20;
constexpr uint32_t kMaxSections = 16;
constexpr uint32_t kMaxProperties = 16384;

// Decoded text may exceed the section size only where names share a value. The
// limit stops damaged files from repeating one large string thousands of times.
constexpr std::size_t kMaxTextReuse = 4;

constexpr uint32_t kDictionaryId = 0;
constexpr uint32_t kCodePageId = 1;

constexpr uint16_t kUtf16 = 1200;
constexpr uint16_t kWindows1252 = 1252;
constexpr uint16_t kUtf8 = 65001;

enum ValueType : uint16_t {
  kVtI2 = 2,
  kVtI4 = 3,
  kVtR4 = 4,
  kVtR8 = 5,
  kVtBool = 11,
  kVtI1 = 16,
  kVtUi1 = 17,
  kVtUi2 = 18,
  kVtUi4 = 19,
  kVtI8 = 20,
  kVtUi8 = 21,
  kVtLpstr = 30,
  kVtLpwstr = 31,
  kVtFiletime = 64,
};

// ── Text ─────────────────────────────────────────────────────────────────────

void AppendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

bool IsValidUtf8(Bytes raw) {
  for (std::size_t i = 0; i < raw.size();) {
    const uint8_t lead = raw[i];
    std::size_t length = 1;
    uint32_t cp = lead;
    uint32_t minimum = 0;
    if (lead >= 0xF0 && lead < 0xF8) {
      length = 4;
      cp = lead & 0x07u;
      minimum = 0x10000;
    } else if (lead >= 0xE0 && lead < 0xF0) {
      length = 3;
      cp = lead & 0x0Fu;
      minimum = 0x800;
    } else if (lead >= 0xC0 && lead < 0xE0) {
      length = 2;
      cp = lead & 0x1Fu;
      minimum = 0x80;
    } else if (lead >= 0x80) {
      return false;
    }
    if (length > raw.size() - i) return false;
    for (std::size_t k = 1; k < length; ++k) {
      if ((raw[i + k] & 0xC0u) != 0x80u) return false;
      cp = (cp << 6) | (raw[i + k] & 0x3Fu);
    }
    if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000))
      return false;
    i += length;
  }
  return true;
}

std::string DecodeUtf16(Bytes raw) {
  const auto unit = [&](std::size_t i) {
    return static_cast<uint32_t>(raw[i]) |
           (static_cast<uint32_t>(raw[i + 1]) << 8);
  };
  std::string out;
  for (std::size_t i = 0; i + 1 < raw.size(); i += 2) {
    uint32_t cp = unit(i);
    if (cp == 0) break;
    if (cp >= 0xD800 && cp < 0xE000) {
      const uint32_t low = i + 3 < raw.size() ? unit(i + 2) : 0;
      if (cp < 0xDC00 && low >= 0xDC00 && low < 0xE000) {
        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
        i += 2;
      } else {
        cp = 0xFFFD;
      }
    }
    AppendUtf8(out, cp);
  }
  return out;
}

std::string DecodeText(Bytes raw, uint16_t code_page) {
  if (code_page == kUtf16) return DecodeUtf16(raw);
  raw = raw.first(static_cast<std::size_t>(
      std::find(raw.begin(), raw.end(), uint8_t{0}) - raw.begin()));
  if (code_page == kUtf8 && IsValidUtf8(raw))
    return std::string(raw.begin(), raw.end());

  // Windows-1252 differs from Latin-1 only in 0x80..0x9F.
  static constexpr std::array<uint16_t, 32> kHigh = {
      0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
      0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
      0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
      0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};
  std::string out;
  for (const uint8_t byte : raw)
    AppendUtf8(out, byte >= 0x80 && byte < 0xA0 ? kHigh[byte - 0x80u] : byte);
  return out;
}

// ── Values ───────────────────────────────────────────────────────────────────

template <typename T>
std::string FormatNumber(T value) {
  std::array<char, 32> buffer{};
  const auto result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  return std::string(buffer.data(), result.ptr);
}

// Converts 100 ns intervals since 1601-01-01 to ISO 8601 with whole seconds.
// Returns an empty string for unset or implausible values.
std::string FormatFiletime(uint64_t ticks) {
  using namespace std::chrono;
  constexpr uint64_t kTicksPerSecond = 10'000'000;
  constexpr int64_t kSecondsTo1970 = 11'644'473'600;
  constexpr int64_t kEndOfYear9999 = 253'402'300'799;

  const int64_t since_epoch =
      static_cast<int64_t>(ticks / kTicksPerSecond) - kSecondsTo1970;
  if (ticks == 0 || since_epoch > kEndOfYear9999) return {};
  const sys_seconds time{seconds{since_epoch}};
  const auto day = floor<days>(time);
  const year_month_day date{day};
  const hh_mm_ss clock{time - day};
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%04d-%02u-%02uT%02d:%02d:%02dZ",
                static_cast<int>(date.year()),
                static_cast<unsigned>(date.month()),
                static_cast<unsigned>(date.day()),
                static_cast<int>(clock.hours().count()),
                static_cast<int>(clock.minutes().count()),
                static_cast<int>(clock.seconds().count()));
  return buffer.data();
}

// ── Section ──────────────────────────────────────────────────────────────────

class Section {
 public:
  explicit Section(Bytes data)
      : data_(data), text_budget_(kMaxTextReuse * data.size()) {
    ByteReader reader(data_);
    reader.Skip(4);  // section size, already applied
    const auto count = reader.ReadU32Le();
    if (!count || *count > kMaxProperties) return;
    for (uint32_t i = 0; i < *count; ++i) {
      const auto id = reader.ReadU32Le();
      const auto offset = reader.ReadU32Le();
      if (!id || !offset) break;
      offsets_.emplace(*id, *offset);
    }
    if (const auto it = offsets_.find(kCodePageId); it != offsets_.end()) {
      ByteReader value = ReaderAt(it->second);
      const auto type = value.ReadU32Le();
      const auto code_page = value.ReadU16Le();
      if (type && (*type & 0xFFFFu) == kVtI2 && code_page)
        code_page_ = *code_page;
    }
  }

  // Property identifiers and the offsets of their values.
  [[nodiscard]] const std::map<uint32_t, uint32_t>& offsets() const {
    return offsets_;
  }

  // Returns identifiers and names in file order. SolidWorks gives some values
  // two names, e.g. "SW-Blattname(Sheet Name)" and "SW-Sheet Name".
  [[nodiscard]] std::vector<std::pair<uint32_t, std::string>> ReadDictionary()
      const {
    std::vector<std::pair<uint32_t, std::string>> names;
    const auto it = offsets_.find(kDictionaryId);
    if (it == offsets_.end()) return names;
    ByteReader reader = ReaderAt(it->second);
    const auto count = reader.ReadU32Le();
    if (!count || *count > kMaxProperties) return names;
    for (uint32_t i = 0; i < *count; ++i) {
      const auto id = reader.ReadU32Le();
      const auto length = reader.ReadU32Le();  // characters, not bytes
      if (!id || !length) break;
      const std::size_t unit = code_page_ == kUtf16 ? 2 : 1;
      if (*length > reader.remaining() / unit) break;
      std::string name =
          DecodeText(reader.ReadSpan(*length * unit), code_page_);
      // Only UTF-16 names are padded to a multiple of four bytes.
      if (code_page_ == kUtf16 && *length % 2 != 0) reader.Skip(2);
      if (!name.empty()) names.emplace_back(*id, std::move(name));
    }
    return names;
  }

  // Returns the OOXML name of the value type at offset.
  [[nodiscard]] std::string ReadTypeName(uint32_t offset) const {
    const auto type = ReaderAt(offset).ReadU16Le();
    if (!type) return "unknown";
    static constexpr std::pair<uint16_t, const char*> kNames[] = {
        {kVtI1, "i1"},       {kVtUi1, "ui1"},       {kVtI2, "i2"},
        {kVtUi2, "ui2"},     {kVtI4, "i4"},         {kVtUi4, "ui4"},
        {kVtI8, "i8"},       {kVtUi8, "ui8"},       {kVtR4, "r4"},
        {kVtR8, "r8"},       {kVtBool, "bool"},     {kVtLpstr, "lpstr"},
        {kVtLpwstr, "lpwstr"}, {kVtFiletime, "filetime"}, {65, "blob"},
    };
    for (const auto& [code, name] : kNames)
      if (code == *type) return name;
    return "vt" + std::to_string(*type);
  }

  // Returns the value at offset as text, or std::nullopt if it is truncated or
  // has an unsupported type.
  [[nodiscard]] std::optional<std::string> ReadValue(uint32_t offset) {
    ByteReader reader = ReaderAt(offset);
    const auto type = reader.ReadU32Le();  // 16-bit type and padding
    if (!type) return std::nullopt;
    const auto format = [](const auto& value, auto convert) {
      return value ? std::optional(FormatNumber(convert(*value)))
                   : std::nullopt;
    };
    const auto same = [](auto v) { return v; };
    switch (*type & 0xFFFFu) {
      case kVtI1:
        return format(reader.ReadU8(),
                      [](uint8_t v) { return int{std::bit_cast<int8_t>(v)}; });
      case kVtUi1:
        return format(reader.ReadU8(), [](uint8_t v) { return unsigned{v}; });
      case kVtI2:
        return format(reader.ReadU16Le(),
                      [](uint16_t v) { return std::bit_cast<int16_t>(v); });
      case kVtUi2:
        return format(reader.ReadU16Le(), same);
      case kVtI4:
        return format(reader.ReadU32Le(),
                      [](uint32_t v) { return std::bit_cast<int32_t>(v); });
      case kVtUi4:
        return format(reader.ReadU32Le(), same);
      case kVtI8:
        return format(reader.ReadU64Le(),
                      [](uint64_t v) { return std::bit_cast<int64_t>(v); });
      case kVtUi8:
        return format(reader.ReadU64Le(), same);
      case kVtR4:
        return format(reader.ReadU32Le(),
                      [](uint32_t v) { return std::bit_cast<float>(v); });
      case kVtR8:
        return format(reader.ReadU64Le(),
                      [](uint64_t v) { return std::bit_cast<double>(v); });
      case kVtBool: {
        const auto value = reader.ReadU16Le();
        if (!value) return std::nullopt;
        return *value != 0 ? "true" : "false";
      }
      case kVtFiletime: {
        const auto value = reader.ReadU64Le();
        if (!value) return std::nullopt;
        return FormatFiletime(*value);
      }
      case kVtLpstr:  // length in bytes, whatever the code page
        return ReadString(reader, 1, code_page_);
      case kVtLpwstr:  // length in UTF-16 code units
        return ReadString(reader, 2, kUtf16);
      default:
        return std::nullopt;
    }
  }

 private:
  [[nodiscard]] ByteReader ReaderAt(uint32_t offset) const {
    return ByteReader(offset <= data_.size() ? data_.subspan(offset)
                                             : Bytes{});
  }

  std::optional<std::string> ReadString(ByteReader& reader, std::size_t unit,
                                        uint16_t code_page) {
    const auto length = reader.ReadU32Le();
    if (!length || *length > reader.remaining() / unit) return std::nullopt;
    const std::size_t size = *length * unit;
    if (size > text_budget_) return std::nullopt;
    text_budget_ -= size;
    return DecodeText(reader.ReadSpan(size), code_page);
  }

  Bytes data_;
  std::size_t text_budget_;
  uint16_t code_page_ = kWindows1252;
  std::map<uint32_t, uint32_t> offsets_;
};

std::optional<Section> FindSection(Bytes data, const FormatId& format_id) {
  ByteReader reader(data);
  const auto byte_order = reader.ReadU16Le();
  const auto version = reader.ReadU16Le();
  if (!byte_order || *byte_order != 0xFFFE || !version || *version > 1)
    return std::nullopt;
  reader.SeekTo(kHeaderSize - 4);
  const auto count = reader.ReadU32Le();
  if (!count || *count > kMaxSections) return std::nullopt;

  for (uint32_t i = 0; i < *count; ++i) {
    if (!reader.CanRead(kSectionEntrySize)) return std::nullopt;
    const Bytes id = reader.ReadSpan(format_id.size());
    const auto offset = reader.ReadU32Le();
    if (!std::equal(id.begin(), id.end(), format_id.begin())) continue;
    if (!offset || *offset > data.size()) return std::nullopt;
    const Bytes section = data.subspan(*offset);
    if (section.size() < 8) return std::nullopt;
    const uint32_t size = ReadU32LeAt(section, 0);
    if (size < 8 || size > section.size()) return std::nullopt;
    return Section(section.first(size));
  }
  return std::nullopt;
}

}  // namespace

// ── Public API ───────────────────────────────────────────────────────────────

std::vector<TypedProperty> ParseTypedOlepsUserDefined(Bytes data) {
  auto section = FindSection(data, kUserDefinedProperties);
  if (!section) return {};
  const auto& offsets = section->offsets();

  std::vector<TypedProperty> out;
  std::set<std::string> seen;
  for (auto& [id, name] : section->ReadDictionary()) {
    if (id == kDictionaryId || id == kCodePageId) continue;
    const auto offset = offsets.find(id);
    if (offset == offsets.end() || !seen.insert(name).second) continue;
    auto property = MakeTypedProperty(
        std::move(name), section->ReadTypeName(offset->second),
        section->ReadValue(offset->second).value_or(""));
    // Formulas are stored unnamed, the named entry holds the evaluated value.
    if (id < kExpressionIdOffset) {
      const auto formula = offsets.find(id + kExpressionIdOffset);
      if (formula != offsets.end())
        property.expression = section->ReadValue(formula->second);
    }
    out.push_back(std::move(property));
  }
  return out;
}

std::map<std::string, std::string> ParseOlepsUserDefined(Bytes data) {
  std::map<std::string, std::string> out;
  for (auto& property : ParseTypedOlepsUserDefined(data))
    out.emplace(std::move(property.name), std::move(property.raw_value));
  return out;
}

std::map<std::string, std::string> ParseOlepsSummaryInformation(Bytes data) {
  auto section = FindSection(data, kSummaryInformation);
  if (!section) return {};

  static constexpr std::pair<uint32_t, const char*> kMappings[] = {
      {2, "Title"},           {3, "Subject"},
      {4, "Author"},          {5, "Keywords"},
      {6, "Comments"},        {8, "LastSavedBy"},
      {12, "CreateDateTime"}, {13, "LastSaveDateTime"},
  };
  std::map<std::string, std::string> out;
  for (const auto& [id, name] : kMappings) {
    const auto it = section->offsets().find(id);
    if (it == section->offsets().end()) continue;
    auto value = section->ReadValue(it->second);
    if (value && !value->empty()) out.emplace(name, std::move(*value));
  }
  return out;
}

}  // namespace openswx::internal
