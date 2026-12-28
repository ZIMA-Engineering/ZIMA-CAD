// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/drawing_geometry.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <tuple>

namespace openswx {
namespace {

constexpr std::array<uint8_t, 3> kUtf16Marker = {0xFF, 0xFE, 0xFF};
constexpr uint32_t kLineOpcode = 80u;
constexpr uint32_t kTwoPointPayload = 4u;
constexpr std::size_t kLinePayloadBytes = 56u;
constexpr uint32_t kArcOpcode = 128u;
constexpr uint32_t kArcPayload = 2u;
// The circle of a symbol in a text, such as the diameter sign.
constexpr uint32_t kSymbolArcPayload = 101u;
constexpr std::size_t kArcPayloadBytes = 104u;
// A filled triangle. The opcode depends on the release that wrote the drawing.
constexpr std::array<uint32_t, 3> kTriangleOpcodes = {92u, 104u, 120u};
constexpr uint32_t kTrianglePayload = 6u;
constexpr std::size_t kTrianglePayloadBytes = 88u;
constexpr uint32_t kTextPayload = 18u;
// A symbol in a text. The prefix is that of a text.
constexpr uint32_t kSymbolPayload = 19u;
constexpr std::size_t kTextPrefixBytes = 52u;
// A text style starts with its own size: 98 bytes plus the UTF-16 font name.
constexpr uint32_t kTextStyleFixedBytes = 98u;
constexpr uint32_t kTextStylePayload = 10u;
constexpr std::size_t kTextStylePrefixBytes = 54u;
// A line style also starts with its own size: 58 bytes plus the pattern name.
constexpr uint32_t kLineStyleFixedBytes = 58u;
constexpr uint32_t kLineStylePayload = 12u;
constexpr std::size_t kLineStylePrefixBytes = 26u;
// Another line style has numbers instead of a name. Hidden cosmetic threads
// have these two. The meaning of most other numbers is not known.
constexpr uint32_t kNumberedStyleBytes = 60u;
constexpr uint32_t kNumberedStylePayload = 9u;
constexpr uint32_t kHiddenStyleNumber = 3u;
constexpr uint32_t kHiddenStyleKind = 32u;
constexpr uint32_t kItalicFlag = 1u;
constexpr uint32_t kUnderlineFlag = 2u;
constexpr uint32_t kBoldFlag = 8u;
constexpr std::size_t kMaximumOwnerDistance = 100000u;
constexpr std::size_t kMaximumTextStyleDistance = 2000u;
constexpr double kDefaultDimensionTextHeightM = 0.0025;
constexpr double kTwoPi = 6.28318530717958647692;

struct SymbolStroke {
  Vec2 start;
  Vec2 end;
};

struct SymbolShape {
  std::string_view library;
  std::string_view name;
  std::span<const SymbolStroke> strokes;
  Vec2 center;
  double radius = 0.0;
};

// The shapes that recent releases store in drawings, relative to the origin
// and the size of the symbol.
constexpr SymbolStroke kDiameter[] = {{{0.34, 0.1}, {0.66, 0.9}}};
constexpr SymbolStroke kPlusMinus[] = {{{0.18, 0.18}, {0.5, 0.18}},
                                       {{0.34, 0.34}, {0.34, 0.66}},
                                       {{0.18, 0.5}, {0.5, 0.5}}};
constexpr SymbolStroke kDepth[] = {{{0.1, 0.8}, {0.74, 0.8}},
                                   {{0.42, 0.8}, {0.42, 0.16}},
                                   {{0.18, 0.544}, {0.42, 0.16}},
                                   {{0.66, 0.544}, {0.42, 0.16}}};
constexpr SymbolStroke kCounterbore[] = {{{0.1, 0.8}, {0.1, 0.16}},
                                         {{0.1, 0.16}, {1.38, 0.16}},
                                         {{1.38, 0.16}, {1.38, 0.8}}};
constexpr SymbolStroke kParallelism[] = {{{0.18, -0.06}, {0.58, 1.06}},
                                         {{0.66, -0.06}, {1.06, 1.06}}};
constexpr SymbolStroke kPerpendicularity[] = {{{0.1, -0.06}, {1.22, -0.06}},
                                              {{0.66, -0.06}, {0.66, 1.06}}};
constexpr SymbolStroke kPosition[] = {{{0.1, 0.5}, {1.22, 0.5}},
                                      {{0.66, -0.06}, {0.66, 1.06}}};
constexpr SymbolStroke kSymmetry[] = {{{0.34, 0.78}, {1.14, 0.78}},
                                      {{0.1, 0.5}, {1.38, 0.5}},
                                      {{0.34, 0.22}, {1.14, 0.22}}};
constexpr SymbolStroke kPlugWeld[] = {{{0.1, 0.1}, {0.1, 0.42}},
                                      {{0.9, 0.1}, {0.9, 0.42}},
                                      {{0.1, 0.42}, {0.9, 0.42}}};
constexpr SymbolShape kSymbolShapes[] = {
    {"MOD", "DIAM", kDiameter, {0.5, 0.5}, 0.28},
    {"MOD", "PM", kPlusMinus, {}, 0.0},
    {"HOLE", "DEPTH", kDepth, {}, 0.0},
    {"HOLE", "SPOT", kCounterbore, {}, 0.0},
    {"IGTOL", "PARA", kParallelism, {}, 0.0},
    {"IGTOL", "PERP", kPerpendicularity, {}, 0.0},
    {"IGTOL", "POSI", kPosition, {0.66, 0.5}, 0.32},
    {"GGTOL", "SYMMETRY", kSymmetry, {}, 0.0},
    {"WELD", "PLUG", kPlugWeld, {}, 0.0},
};

uint16_t ReadU16Le(std::span<const uint8_t> data, std::size_t offset) {
  return static_cast<uint16_t>(data[offset]) |
         static_cast<uint16_t>(static_cast<uint16_t>(data[offset + 1]) << 8u);
}

uint32_t ReadU32Le(std::span<const uint8_t> data, std::size_t offset) {
  return static_cast<uint32_t>(data[offset]) |
         (static_cast<uint32_t>(data[offset + 1]) << 8u) |
         (static_cast<uint32_t>(data[offset + 2]) << 16u) |
         (static_cast<uint32_t>(data[offset + 3]) << 24u);
}

// A text starts with its own size: a number of bytes that depends on the
// release, plus 10 bytes for each character.
bool IsTextCommand(std::span<const uint8_t> data, std::size_t offset) {
  constexpr std::array<uint32_t, 3> kFixedBytes = {
      130u, 138u, 146u}; // SolidWorks 2008, 2009, 2010 and later
  constexpr std::size_t kUnitsOffset = 51u;
  if (offset > data.size() || data.size() - offset < kTextPrefixBytes ||
      ReadU32Le(data, offset + 4u) != kTextPayload)
    return false;
  const uint32_t opcode = ReadU32Le(data, offset);
  const uint32_t units = data[offset + kUnitsOffset];
  return std::any_of(
      kFixedBytes.begin(), kFixedBytes.end(),
      [&](uint32_t fixed) { return opcode == fixed + 10u * units; });
}

double ReadF64Le(std::span<const uint8_t> data, std::size_t offset) {
  std::array<uint8_t, sizeof(double)> bytes{};
  std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), bytes.size(),
              bytes.begin());
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  std::reverse(bytes.begin(), bytes.end());
#endif
  double value = 0.0;
  std::memcpy(&value, bytes.data(), sizeof(value));
  return value;
}

float ReadF32Le(std::span<const uint8_t> data, std::size_t offset) {
  std::array<uint8_t, sizeof(float)> bytes{};
  std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), bytes.size(),
              bytes.begin());
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  std::reverse(bytes.begin(), bytes.end());
#endif
  float value = 0.0F;
  std::memcpy(&value, bytes.data(), sizeof(value));
  return value;
}

void AppendUtf8(std::string &output, uint16_t codepoint) {
  if (codepoint <= 0x7Fu) {
    output.push_back(static_cast<char>(codepoint));
  } else if (codepoint <= 0x7FFu) {
    output.push_back(static_cast<char>(0xC0u | (codepoint >> 6u)));
    output.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
  } else {
    output.push_back(static_cast<char>(0xE0u | (codepoint >> 12u)));
    output.push_back(static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu)));
    output.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
  }
}

std::optional<std::string> ReadUtf16Field(std::span<const uint8_t> data,
                                          std::size_t offset) {
  if (offset + 4u > data.size() ||
      !std::equal(kUtf16Marker.begin(), kUtf16Marker.end(),
                  data.begin() + static_cast<std::ptrdiff_t>(offset))) {
    return std::nullopt;
  }
  const std::size_t units = data[offset + 3u];
  const std::size_t start = offset + 4u;
  if (units == 0u || units == 0xFFu || units > 127u ||
      units > (data.size() - start) / 2u) {
    return std::nullopt;
  }
  std::string value;
  value.reserve(units);
  for (std::size_t index = 0; index < units; ++index) {
    const uint16_t codepoint = ReadU16Le(data, start + index * 2u);
    if (codepoint == 0u || (codepoint >= 0xD800u && codepoint <= 0xDFFFu)) {
      return std::nullopt;
    }
    AppendUtf8(value, codepoint);
  }
  return value;
}

struct ViewReference {
  std::size_t offset = 0;
  std::string name;
};

struct ObjectReference {
  std::size_t offset = 0;
  uint32_t id = 0;
};

struct TextStyleReference {
  std::size_t offset = 0;
  double height_m = 0.0;
  std::string font_family;
  uint32_t flags = 0;
};

struct LineStyleReference {
  std::size_t offset = 0;
  LineStyle style;
  /// The number of the layer, or -1 without one.
  uint32_t layer = 0xFFFFFFFFu;
};

struct SectionCalloutOwnership {
  std::size_t begin = 0;
  std::size_t end = 0;
  std::set<uint32_t> target_object_ids;
};

std::vector<ViewReference>
FindViewReferences(std::span<const uint8_t> data,
                   const std::set<std::string> &known_names) {
  std::vector<ViewReference> references;
  for (std::size_t offset = 0; offset + 4u <= data.size(); ++offset) {
    auto field = ReadUtf16Field(data, offset);
    if (!field)
      continue;
    for (const std::string &name : known_names) {
      if (field->size() > name.size() &&
          field->compare(field->size() - name.size(), name.size(), name) == 0 &&
          (*field)[field->size() - name.size() - 1u] == '@') {
        references.push_back({offset, name});
        break;
      }
    }
    offset += 3u;
  }
  return references;
}

std::vector<ViewReference>
FindExactReferences(std::span<const uint8_t> data,
                    const std::set<std::string> &known_names) {
  std::vector<ViewReference> references;
  for (std::size_t offset = 0; offset + 4u <= data.size(); ++offset) {
    const auto field = ReadUtf16Field(data, offset);
    if (field && known_names.contains(*field)) {
      references.push_back({offset, *field});
    }
    if (field)
      offset += 3u;
  }
  return references;
}

std::vector<ViewReference>
FindSheetEndReferences(std::span<const uint8_t> data,
                       std::span<const std::string> sheet_names) {
  std::vector<ViewReference> references;
  for (std::size_t offset = 0; offset + 4u <= data.size(); ++offset) {
    const auto field = ReadUtf16Field(data, offset);
    if (!field)
      continue;
    for (const std::string &sheet_name : sheet_names) {
      if (*field == sheet_name || (field->starts_with(sheet_name) &&
                                   field->size() > sheet_name.size() &&
                                   (*field)[sheet_name.size()] == '-')) {
        references.push_back({offset, sheet_name});
        break;
      }
    }
    offset += 3u;
  }
  return references;
}

const ViewReference *
FindSheetEndOwner(const std::vector<ViewReference> &references,
                  std::size_t offset) {
  const auto owner =
      std::lower_bound(references.begin(), references.end(), offset,
                       [](const ViewReference &reference, std::size_t value) {
                         return reference.offset < value;
                       });
  return owner == references.end() ? nullptr : &*owner;
}

LinePattern LinePatternNamed(std::string_view name) {
  if (name == "HIDDEN")
    return LinePattern::kHidden;
  if (name == "CENTER")
    return LinePattern::kCenter;
  if (name == "CHAIN")
    return LinePattern::kChain;
  if (name == "CHAIN_THICK" || name == "CHAIN_THICK2")
    return LinePattern::kChainThick;
  if (name == "PHANTOM")
    return LinePattern::kPhantom;
  if (name == "STITCH")
    return LinePattern::kStitch;
  return LinePattern::kSolid;
}

// Reads the colour and line styles. Each applies to all commands up to the
// next one. A numbered style only changes the pattern of the named one before.
std::vector<LineStyleReference> FindLineStyles(std::span<const uint8_t> data) {
  std::vector<LineStyleReference> styles;
  LineStyleReference named{};
  for (std::size_t offset = 0;
       offset + kLineStylePrefixBytes + 4u <= data.size(); ++offset) {
    if (ReadU32Le(data, offset) == kNumberedStyleBytes &&
        ReadU32Le(data, offset + 4u) == kNumberedStylePayload &&
        data.size() - offset >= kNumberedStyleBytes) {
      LineStyleReference style = named;
      style.offset = offset;
      if (ReadU32Le(data, offset + 20u) == kHiddenStyleNumber &&
          ReadU32Le(data, offset + 30u) == kHiddenStyleKind)
        style.style.pattern = LinePattern::kHidden;
      if (!styles.empty())
        styles.push_back(style);
      continue;
    }
    if (ReadU32Le(data, offset + 4u) != kLineStylePayload ||
        ReadU32Le(data, offset) !=
            kLineStyleFixedBytes +
                2u * data[offset + kLineStylePrefixBytes + 3u]) {
      continue;
    }
    const auto name = ReadUtf16Field(data, offset + kLineStylePrefixBytes);
    if (!name)
      continue;
    LineStyle style;
    style.rgb = static_cast<uint32_t>(data[offset + 8u]) << 16u |
                static_cast<uint32_t>(data[offset + 9u]) << 8u |
                static_cast<uint32_t>(data[offset + 10u]);
    style.pattern = LinePatternNamed(*name);
    // This is swLineWeights_e.
    const uint32_t weight = ReadU32Le(data, offset + 12u);
    style.source_line_weight = weight <= 10u ? static_cast<int>(weight) : 0;
    named = {offset, style, ReadU32Le(data, offset + 18u)};
    styles.push_back(named);
    offset += kLineStylePrefixBytes - 1u;
  }
  return styles;
}

const LineStyleReference *
FindLineStyleReference(const std::vector<LineStyleReference> &styles,
                       std::size_t offset) {
  const auto next = std::upper_bound(
      styles.begin(), styles.end(), offset,
      [](std::size_t value, const LineStyleReference &reference) {
        return value < reference.offset;
      });
  return next == styles.begin() ? nullptr : &*std::prev(next);
}

LineStyle FindLineStyle(const std::vector<LineStyleReference> &styles,
                        std::size_t offset) {
  const LineStyleReference *reference = FindLineStyleReference(styles, offset);
  return reference == nullptr ? LineStyle{} : reference->style;
}

std::vector<ObjectReference>
FindObjectReferences(std::span<const uint8_t> data) {
  constexpr std::string_view kPrefix = "<objID=";
  std::vector<ObjectReference> references;
  for (std::size_t offset = 0; offset + 4u <= data.size(); ++offset) {
    const auto field = ReadUtf16Field(data, offset);
    if (!field || !field->starts_with(kPrefix) || !field->ends_with('>')) {
      continue;
    }
    const std::string_view digits(*field);
    uint32_t id = 0;
    const char *first =
        digits.data() + static_cast<std::ptrdiff_t>(kPrefix.size());
    const char *last =
        digits.data() + static_cast<std::ptrdiff_t>(digits.size() - 1u);
    const auto parsed = std::from_chars(first, last, id);
    if (parsed.ec == std::errc{} && parsed.ptr == last && id != 0u) {
      references.push_back({offset, id});
    }
    offset += 3u;
  }
  return references;
}

std::vector<TextStyleReference> FindTextStyles(std::span<const uint8_t> data) {
  std::vector<TextStyleReference> styles;
  for (std::size_t offset = 0; offset + kTextStylePrefixBytes <= data.size();
       ++offset) {
    if (ReadU32Le(data, offset + 4u) != kTextStylePayload ||
        ReadU32Le(data, offset) !=
            kTextStyleFixedBytes + 2u * data[offset + 43u]) {
      continue;
    }
    double height = ReadF64Le(data, offset + 8u);
    if (height == -1.0) {
      const uint32_t points = ReadU32Le(data, offset + 16u);
      if (points == 0u || points > 72u)
        continue;
      height = static_cast<double>(points) * 0.0254 / 72.0 * 0.75;
    }
    const auto style_name = ReadUtf16Field(data, offset + 40u);
    if (!style_name || style_name->empty() || !std::isfinite(height) ||
        height < 0.0001 || height > 0.02) {
      continue;
    }
    styles.push_back({offset, height, *style_name,
                      ReadU32Le(data, offset + 36u)});
    offset += kTextStylePrefixBytes - 1u;
  }
  return styles;
}

const TextStyleReference *
FindTextStyle(const std::vector<TextStyleReference> &styles,
              std::size_t offset) {
  const auto next = std::upper_bound(
      styles.begin(), styles.end(), offset,
      [](std::size_t value, const TextStyleReference &reference) {
        return value < reference.offset;
      });
  if (next == styles.begin())
    return nullptr;
  const auto &style = *std::prev(next);
  return offset - style.offset <= kMaximumTextStyleDistance ? &style : nullptr;
}

std::optional<double> ReadTextRenderedWidth(std::span<const uint8_t> data,
                                            std::size_t field_offset) {
  if (field_offset + 4u > data.size())
    return std::nullopt;
  const std::size_t units = data[field_offset + 3u];
  const std::size_t suffix = field_offset + 4u + units * 2u;
  if (units == 0u || units == 0xFFu || suffix + 6u > data.size() ||
      ReadU16Le(data, suffix) != 1u ||
      ReadU32Le(data, suffix + 2u) != units ||
      units > (data.size() - suffix - 6u) / sizeof(float)) {
    return std::nullopt;
  }

  double width = 0.0;
  for (std::size_t index = 0; index < units; ++index) {
    const float advance =
        ReadF32Le(data, suffix + 6u + index * sizeof(float));
    if (!std::isfinite(advance) || advance < 0.0F || advance > 1.0F)
      return std::nullopt;
    width += advance;
  }
  return width > 0.0 && width <= 2.0 ? std::optional<double>(width)
                                     : std::nullopt;
}

bool IsSheetCoordinate(double value, double maximum) {
  return std::isfinite(value) && value >= 0.0 && value <= maximum;
}

const ViewReference *FindOwner(const std::vector<ViewReference> &references,
                               std::size_t offset) {
  const auto owner =
      std::upper_bound(references.begin(), references.end(), offset,
                       [](std::size_t value, const ViewReference &reference) {
                         return value < reference.offset;
                       });
  if (owner == references.begin())
    return nullptr;
  const ViewReference &reference = *std::prev(owner);
  if (offset - reference.offset > kMaximumOwnerDistance)
    return nullptr;
  return &reference;
}

const ObjectReference *
FindObjectOwner(const std::vector<ObjectReference> &references,
                std::size_t offset) {
  const auto owner =
      std::upper_bound(references.begin(), references.end(), offset,
                       [](std::size_t value, const ObjectReference &reference) {
                         return value < reference.offset;
                       });
  if (owner == references.begin())
    return nullptr;
  const ObjectReference &reference = *std::prev(owner);
  if (offset - reference.offset > kMaximumOwnerDistance)
    return nullptr;
  return &reference;
}

std::vector<SectionCalloutOwnership> FindSectionCalloutOwnership(
    std::span<const uint8_t> data,
    const std::vector<ObjectReference> &object_references) {
  std::vector<std::size_t> boundaries;
  for (std::size_t offset = 0; offset + 4u <= data.size(); ++offset) {
    const auto field = ReadUtf16Field(data, offset);
    if (!field)
      continue;
    if (field->starts_with("Display State-") ||
        field->starts_with("Stav zobrazení-")) {
      boundaries.push_back(offset);
    }
    offset += 3u;
  }
  boundaries.push_back(data.size());

  std::vector<SectionCalloutOwnership> ownership;
  for (std::size_t index = 0; index + 1u < boundaries.size(); ++index) {
    const std::size_t begin = boundaries[index];
    const std::size_t end = boundaries[index + 1u];
    bool has_cutting_line_pattern = false;
    for (std::size_t offset = begin; offset + 4u <= end; ++offset) {
      const auto field = ReadUtf16Field(data, offset);
      if (field && (*field == "CHAIN_THICK" || *field == "CHAIN_THICK2")) {
        has_cutting_line_pattern = true;
        break;
      }
    }
    if (!has_cutting_line_pattern)
      continue;
    std::map<char, std::size_t> letters;
    for (std::size_t offset = begin; offset + kTextPrefixBytes <= end;
         ++offset) {
      if (!IsTextCommand(data, offset))
        continue;
      const auto value = ReadUtf16Field(data, offset + 48u);
      if (value && value->size() == 1u && (*value)[0] >= 'A' &&
          (*value)[0] <= 'Z') {
        ++letters[(*value)[0]];
      }
    }
    std::set<uint32_t> targets;
    for (const auto [letter, count] : letters) {
      if (count < 2u)
        continue;
      const std::string label{letter, '-', letter};
      const std::size_t search_end = std::min(data.size(), end + 100000u);
      for (std::size_t offset = end; offset + kTextPrefixBytes <= search_end;
           ++offset) {
        if (!IsTextCommand(data, offset))
          continue;
        const auto value = ReadUtf16Field(data, offset + 48u);
        if (!value || *value != label)
          continue;
        if (const ObjectReference *object =
                FindObjectOwner(object_references, offset)) {
          targets.insert(object->id);
        }
        break;
      }
    }
    if (!targets.empty())
      ownership.push_back({begin, end, std::move(targets)});
  }
  return ownership;
}

std::optional<std::string>
SelectOwnerLabel(std::size_t offset,
                 const std::vector<ObjectReference> &object_references,
                 const std::set<uint32_t> &selected_object_ids,
                 const std::vector<ViewReference> &view_references,
                 const std::set<std::string> &selected_view_names,
                 const std::vector<SectionCalloutOwnership> &section_callouts) {
  const auto section =
      std::find_if(section_callouts.begin(), section_callouts.end(),
                   [&](const SectionCalloutOwnership &candidate) {
                     return offset >= candidate.begin && offset < candidate.end;
                   });
  if (section != section_callouts.end()) {
    const auto target = std::find_first_of(
        section->target_object_ids.begin(), section->target_object_ids.end(),
        selected_object_ids.begin(), selected_object_ids.end());
    if (target == section->target_object_ids.end())
      return std::nullopt;
    return "section-callout=" + std::to_string(*target);
  }
  if (!selected_object_ids.empty()) {
    if (const ObjectReference *object =
            FindObjectOwner(object_references, offset)) {
      if (!selected_object_ids.contains(object->id))
        return std::nullopt;
      return "objID=" + std::to_string(object->id);
    }
  }
  const ViewReference *view = FindOwner(view_references, offset);
  if (view == nullptr || !selected_view_names.contains(view->name)) {
    return std::nullopt;
  }
  return view->name;
}

// Finds the selected view, object or sheet that owns a display-list command.
class OwnerFinder {
public:
  // Returns nothing if no command can belong to the selection.
  static std::optional<OwnerFinder>
  Create(std::span<const uint8_t> display_lists,
         std::span<const std::string> all_view_names,
         std::span<const std::string> selected_view_names,
         std::span<const uint32_t> selected_object_ids,
         std::span<const std::string> all_sheet_names,
         std::string_view selected_sheet_name,
         std::span<const uint32_t> hidden_layers) {
    const std::set<std::string> known(all_view_names.begin(),
                                      all_view_names.end());
    OwnerFinder finder;
    finder.selected_views_.insert(selected_view_names.begin(),
                                  selected_view_names.end());
    finder.selected_objects_.insert(selected_object_ids.begin(),
                                    selected_object_ids.end());
    if (!all_sheet_names.empty())
      finder.selected_sheet_ = selected_sheet_name;
    finder.only_sheet_ = all_sheet_names.size() == 1u &&
                         all_sheet_names.front() == selected_sheet_name;
    if ((known.empty() || finder.selected_views_.empty()) &&
        finder.selected_objects_.empty() && finder.selected_sheet_.empty()) {
      return std::nullopt;
    }
    finder.views_ = FindViewReferences(display_lists, known);
    finder.objects_ = FindObjectReferences(display_lists);
    finder.section_callouts_ =
        FindSectionCalloutOwnership(display_lists, finder.objects_);
    finder.sheet_ends_ = FindSheetEndReferences(display_lists, all_sheet_names);
    if (finder.views_.empty() && finder.objects_.empty() &&
        finder.sheet_ends_.empty()) {
      return std::nullopt;
    }
    finder.hidden_layers_.insert(hidden_layers.begin(), hidden_layers.end());
    if (!finder.hidden_layers_.empty())
      finder.line_styles_ = FindLineStyles(display_lists);
    return finder;
  }

  /// Nothing for commands of other sheets or on hidden layers.
  std::optional<std::string> Label(std::size_t offset) const {
    const LineStyleReference *line_style =
        FindLineStyleReference(line_styles_, offset);
    if (line_style != nullptr && hidden_layers_.contains(line_style->layer))
      return std::nullopt;
    auto label = SelectOwnerLabel(offset, objects_, selected_objects_, views_,
                                  selected_views_, section_callouts_);
    if (!label && !selected_sheet_.empty()) {
      const ViewReference *sheet = FindSheetEndOwner(sheet_ends_, offset);
      if (sheet != nullptr && sheet->name == selected_sheet_)
        label = "sheet=" + sheet->name;
      // Older releases write no object IDs. The annotations of the views then
      // follow the name of the sheet, which is certain for a single sheet.
      if (sheet == nullptr && only_sheet_ && objects_.empty() &&
          !sheet_ends_.empty())
        label = "sheet=" + selected_sheet_;
    }
    return label;
  }

private:
  std::set<std::string> selected_views_;
  std::set<uint32_t> selected_objects_;
  std::string selected_sheet_;
  bool only_sheet_ = false;
  std::vector<ViewReference> views_;
  std::vector<ObjectReference> objects_;
  std::vector<SectionCalloutOwnership> section_callouts_;
  std::vector<ViewReference> sheet_ends_;
  std::set<uint32_t> hidden_layers_;
  std::vector<LineStyleReference> line_styles_;
};

// Each object keeps the schema version of the release that created it. A
// drawing therefore mixes versions, and a missing one drops its annotations as
// soon as any other object of the sheet is recognized.
bool IsObjectSchemaVersion(uint16_t version) {
  constexpr std::array<uint16_t, 6> kIrregular = {3100u, 3400u, 3800u,
                                                  4545u, 4700u, 12800u};
  return (version >= 5000u && version <= 25000u && version % 1000u == 0u) ||
         std::find(kIrregular.begin(), kIrregular.end(), version) !=
             kIrregular.end();
}

// Finds the IDs of notes that contain other objects, such as a balloon within a
// line of text. An array of links takes the place of the usual zeros there: its
// class, the number of links and the class of the first link. A class has its
// name at the first use and a token afterwards. The two classes are declared
// together, so that their tokens differ by 2.
std::vector<std::size_t>
FindIdsBeforeLinkedObjects(std::span<const uint8_t> definition) {
  constexpr std::string_view kClass = "moLinkedDispObjArray_c";
  constexpr std::array<uint8_t, 6> kDeclaration = {
      0xFF, 0xFF, 0x01, 0x00, static_cast<uint8_t>(kClass.size()), 0x00};
  // The line style before the ID ends with the scale -1 and a zero.
  constexpr std::array<uint8_t, 8> kStyleEnd = {0x00, 0x00, 0x80, 0xBF,
                                                0x00, 0x00, 0x00, 0x00};
  constexpr uint16_t kMaximumLinks = 256u;
  const std::size_t prefix = kStyleEnd.size() + 4u;
  std::vector<std::size_t> ids;
  const auto name = std::search(definition.begin(), definition.end(),
                                kClass.begin(), kClass.end());
  if (name == definition.end())
    return ids;
  const auto name_offset = static_cast<std::size_t>(name - definition.begin());
  if (name_offset < kDeclaration.size())
    return ids;
  const std::size_t declaration = name_offset - kDeclaration.size();
  const auto follows_style = [&](std::size_t offset) {
    return offset >= prefix &&
           std::equal(kStyleEnd.begin(), kStyleEnd.end(),
                      definition.begin() +
                          static_cast<std::ptrdiff_t>(offset - prefix));
  };
  if (!std::equal(kDeclaration.begin(), kDeclaration.end(),
                  definition.begin() +
                      static_cast<std::ptrdiff_t>(declaration)))
    return ids;
  if (follows_style(declaration))
    ids.push_back(declaration - 4u);
  for (std::size_t offset = declaration + kDeclaration.size() + kClass.size();
       offset + 6u <= definition.size(); ++offset) {
    const uint16_t token = ReadU16Le(definition, offset);
    const uint16_t count = ReadU16Le(definition, offset + 2u);
    if ((token & 0x8000u) != 0u && count != 0u && count <= kMaximumLinks &&
        ReadU16Le(definition, offset + 4u) == token + 2u &&
        follows_style(offset))
      ids.push_back(offset - 4u);
  }
  return ids;
}

} // namespace

std::vector<uint32_t>
DrawingGeometryReader::ReadHiddenLayers(std::span<const uint8_t> definition) {
  // The class is followed by the number of layers, zero, the state of each
  // layer and -1. The state is 3 for layers that are shown and 0 for hidden
  // ones. The meaning of 2 is not known.
  constexpr std::string_view kClass = "moLayerMask_c";
  constexpr uint32_t kMaximumLayers = 4096u;
  constexpr uint32_t kMaximumState = 3u;
  const auto found = std::search(definition.begin(), definition.end(),
                                 kClass.begin(), kClass.end());
  if (found == definition.end())
    return {};
  const std::span<const uint8_t> data = definition.subspan(
      static_cast<std::size_t>(found - definition.begin()) + kClass.size());
  if (data.size() < 8u)
    return {};
  const uint32_t count = ReadU32Le(data, 0u);
  if (count > kMaximumLayers || data.size() / 4u < count + 3u ||
      ReadU32Le(data, 4u) != 0u ||
      ReadU32Le(data, 8u + 4u * count) != 0xFFFFFFFFu)
    return {};
  std::vector<uint32_t> hidden;
  for (uint32_t layer = 0; layer < count; ++layer) {
    const uint32_t state = ReadU32Le(data, 8u + 4u * layer);
    if (state > kMaximumState)
      return {};
    if (state == 0u)
      hidden.push_back(layer);
  }
  return hidden;
}

Result<std::vector<Line2D>> DrawingGeometryReader::ReadDisplayListLines(
    std::span<const uint8_t> display_lists,
    std::span<const std::string> all_view_names,
    std::span<const std::string> selected_view_names, double sheet_width_m,
    double sheet_height_m, std::span<const uint32_t> selected_object_ids,
    std::span<const std::string> all_sheet_names,
    std::string_view selected_sheet_name,
    std::span<const uint32_t> hidden_layers) {
  if (!std::isfinite(sheet_width_m) || !std::isfinite(sheet_height_m) ||
      sheet_width_m <= 0.0 || sheet_height_m <= 0.0) {
    return Result<std::vector<Line2D>>::Err(
        "DisplayLists line reader requires a physical sheet size");
  }
  const auto owners = OwnerFinder::Create(
      display_lists, all_view_names, selected_view_names, selected_object_ids,
      all_sheet_names, selected_sheet_name, hidden_layers);
  if (!owners)
    return Result<std::vector<Line2D>>::Ok({});

  const auto line_styles = FindLineStyles(display_lists);
  std::vector<Line2D> lines;
  std::set<std::tuple<double, double, double, double>> seen;
  for (std::size_t offset = 0;
       offset + kLinePayloadBytes <= display_lists.size(); ++offset) {
    if (ReadU32Le(display_lists, offset) != kLineOpcode ||
        ReadU32Le(display_lists, offset + 4u) != kTwoPointPayload) {
      continue;
    }
    const auto owner_label = owners->Label(offset);
    if (!owner_label)
      continue;

    const Vec2 start = {ReadF64Le(display_lists, offset + 8u),
                        ReadF64Le(display_lists, offset + 16u)};
    const double start_z = ReadF64Le(display_lists, offset + 24u);
    const Vec2 end = {ReadF64Le(display_lists, offset + 32u),
                      ReadF64Le(display_lists, offset + 40u)};
    const double end_z = ReadF64Le(display_lists, offset + 48u);
    // X/Y are already sheet coordinates. A leader attached to an isometric
    // model point can retain a different Z at each endpoint.
    if (!IsSheetCoordinate(start.x, sheet_width_m) ||
        !IsSheetCoordinate(end.x, sheet_width_m) ||
        !IsSheetCoordinate(start.y, sheet_height_m) ||
        !IsSheetCoordinate(end.y, sheet_height_m) || !std::isfinite(start_z) ||
        !std::isfinite(end_z) || std::abs(start_z) > 1000.0 ||
        std::abs(end_z) > 1000.0) {
      continue;
    }
    const double length = std::hypot(end.x - start.x, end.y - start.y);
    if (!std::isfinite(length) || length <= 1e-10 ||
        length > std::hypot(sheet_width_m, sheet_height_m) + 1e-9) {
      continue;
    }
    const auto key = std::make_tuple(start.x, start.y, end.x, end.y);
    const auto reverse = std::make_tuple(end.x, end.y, start.x, start.y);
    if (seen.contains(key) || seen.contains(reverse))
      continue;
    seen.insert(key);
    const LineStyle style = FindLineStyle(line_styles, offset);
    lines.push_back(Line2D{start, end, style,
                           "Contents/DisplayLists/line/" + *owner_label});
    offset += kLinePayloadBytes - 1u;
  }
  return Result<std::vector<Line2D>>::Ok(std::move(lines));
}

Result<std::vector<Arc2D>> DrawingGeometryReader::ReadDisplayListArcs(
    std::span<const uint8_t> display_lists,
    std::span<const std::string> all_view_names,
    std::span<const std::string> selected_view_names, double sheet_width_m,
    double sheet_height_m, std::span<const uint32_t> selected_object_ids,
    std::span<const std::string> all_sheet_names,
    std::string_view selected_sheet_name,
    std::span<const uint32_t> hidden_layers) {
  if (!std::isfinite(sheet_width_m) || !std::isfinite(sheet_height_m) ||
      sheet_width_m <= 0.0 || sheet_height_m <= 0.0) {
    return Result<std::vector<Arc2D>>::Err(
        "DisplayLists arc reader requires a physical sheet size");
  }
  const auto owners = OwnerFinder::Create(
      display_lists, all_view_names, selected_view_names, selected_object_ids,
      all_sheet_names, selected_sheet_name, hidden_layers);
  if (!owners)
    return Result<std::vector<Arc2D>>::Ok({});

  const auto line_styles = FindLineStyles(display_lists);
  std::vector<Arc2D> arcs;
  std::set<std::tuple<double, double, double, double, double, double, bool>>
      seen;
  for (std::size_t offset = 0;
       offset + kArcPayloadBytes <= display_lists.size(); ++offset) {
    if (ReadU32Le(display_lists, offset) != kArcOpcode ||
        (ReadU32Le(display_lists, offset + 4u) != kArcPayload &&
         ReadU32Le(display_lists, offset + 4u) != kSymbolArcPayload)) {
      continue;
    }
    const auto owner_label = owners->Label(offset);
    if (!owner_label)
      continue;

    const Vec2 start = {ReadF64Le(display_lists, offset + 8u),
                        ReadF64Le(display_lists, offset + 16u)};
    const double start_z = ReadF64Le(display_lists, offset + 24u);
    const Vec2 end = {ReadF64Le(display_lists, offset + 32u),
                      ReadF64Le(display_lists, offset + 40u)};
    const double end_z = ReadF64Le(display_lists, offset + 48u);
    const Vec2 center = {ReadF64Le(display_lists, offset + 56u),
                         ReadF64Le(display_lists, offset + 64u)};
    const double center_z = ReadF64Le(display_lists, offset + 72u);
    const double normal_x = ReadF64Le(display_lists, offset + 80u);
    const double normal_y = ReadF64Le(display_lists, offset + 88u);
    const double normal_z = ReadF64Le(display_lists, offset + 96u);
    if (!IsSheetCoordinate(start.x, sheet_width_m) ||
        !IsSheetCoordinate(end.x, sheet_width_m) ||
        !IsSheetCoordinate(center.x, sheet_width_m) ||
        !IsSheetCoordinate(start.y, sheet_height_m) ||
        !IsSheetCoordinate(end.y, sheet_height_m) ||
        !IsSheetCoordinate(center.y, sheet_height_m) ||
        !std::isfinite(start_z) || !std::isfinite(end_z) ||
        !std::isfinite(center_z) || !std::isfinite(normal_x) ||
        !std::isfinite(normal_y) || !std::isfinite(normal_z) ||
        std::abs(start_z - end_z) > 1e-8 ||
        std::abs(start_z - center_z) > 1e-8 || std::abs(normal_x) > 1e-8 ||
        std::abs(normal_y) > 1e-8 ||
        std::abs(std::abs(normal_z) - 1.0) > 1e-8) {
      continue;
    }
    const double start_radius =
        std::hypot(start.x - center.x, start.y - center.y);
    const double end_radius = std::hypot(end.x - center.x, end.y - center.y);
    if (!std::isfinite(start_radius) || start_radius <= 1e-6 ||
        start_radius > std::hypot(sheet_width_m, sheet_height_m) ||
        std::abs(start_radius - end_radius) >
            std::max(1e-7, start_radius * 1e-5)) {
      continue;
    }
    const bool filled =
        ReadU32Le(display_lists, offset + 4u) == kArcPayload &&
        offset + kArcPayloadBytes + 4u <= display_lists.size() &&
        ReadU32Le(display_lists, offset + kArcPayloadBytes) == 1u;
    const auto key = std::make_tuple(start.x, start.y, end.x, end.y, center.x,
                                     center.y, filled);
    if (!seen.insert(key).second)
      continue;
    const LineStyle style = FindLineStyle(line_styles, offset);
    arcs.push_back(Arc2D{start, end, center, normal_z, style,
                         "Contents/DisplayLists/arc/" + *owner_label, filled});
    offset += kArcPayloadBytes - 1u;
  }
  return Result<std::vector<Arc2D>>::Ok(std::move(arcs));
}

Result<DisplaySymbols> DrawingGeometryReader::ReadDisplayListSymbols(
    std::span<const uint8_t> display_lists,
    std::span<const std::string> all_view_names,
    std::span<const std::string> selected_view_names, double sheet_width_m,
    double sheet_height_m, std::span<const uint32_t> selected_object_ids,
    std::span<const std::string> all_sheet_names,
    std::string_view selected_sheet_name,
    std::span<const uint32_t> hidden_layers) {
  if (!std::isfinite(sheet_width_m) || !std::isfinite(sheet_height_m) ||
      sheet_width_m <= 0.0 || sheet_height_m <= 0.0) {
    return Result<DisplaySymbols>::Err(
        "DisplayLists symbol reader requires a physical sheet size");
  }
  const auto owners = OwnerFinder::Create(
      display_lists, all_view_names, selected_view_names, selected_object_ids,
      all_sheet_names, selected_sheet_name, hidden_layers);
  if (!owners)
    return Result<DisplaySymbols>::Ok({});

  const auto line_styles = FindLineStyles(display_lists);
  DisplaySymbols symbols;
  std::set<std::tuple<double, double, std::string>> seen;
  std::set<std::string> unknown;
  for (std::size_t offset = 0;
       offset + kTextPrefixBytes <= display_lists.size(); ++offset) {
    if (ReadU32Le(display_lists, offset + 4u) != kSymbolPayload)
      continue;
    const auto library =
        ReadUtf16Field(display_lists, offset + kTextPrefixBytes);
    if (!library)
      continue;
    // A marker and a count precede the UTF-16 characters.
    const std::size_t name_offset =
        offset + kTextPrefixBytes + 4u +
        2u * display_lists[offset + kTextPrefixBytes + 3u];
    const auto name = ReadUtf16Field(display_lists, name_offset);
    if (!name)
      continue;
    const std::size_t end =
        name_offset + 4u + 2u * display_lists[name_offset + 3u];
    if (end + 12u <= display_lists.size()) {
      // The number of lines and circles, followed by the first one.
      const uint32_t opcode = ReadU32Le(display_lists, end + 4u);
      const uint32_t payload = ReadU32Le(display_lists, end + 8u);
      if ((opcode == kLineOpcode && payload == kTwoPointPayload) ||
          (opcode == kArcOpcode &&
           (payload == kArcPayload || payload == kSymbolArcPayload)))
        continue;
    }
    const auto owner_label = owners->Label(offset);
    if (!owner_label)
      continue;

    const Vec2 origin = {ReadF64Le(display_lists, offset + 8u),
                         ReadF64Le(display_lists, offset + 16u)};
    const double rotation = ReadF64Le(display_lists, offset + 36u);
    const double size = ReadF64Le(display_lists, offset + 44u);
    if (!IsSheetCoordinate(origin.x, sheet_width_m) ||
        !IsSheetCoordinate(origin.y, sheet_height_m) ||
        !std::isfinite(rotation) || !std::isfinite(size) || size <= 1e-5 ||
        size > sheet_height_m)
      continue;
    const std::string full_name = *library + "-" + *name;
    if (!seen.emplace(origin.x, origin.y, full_name).second)
      continue;
    const auto shape = std::find_if(
        std::begin(kSymbolShapes), std::end(kSymbolShapes),
        [&](const SymbolShape &candidate) {
          return candidate.library == *library && candidate.name == *name;
        });
    if (shape == std::end(kSymbolShapes)) {
      if (unknown.insert(full_name).second)
        symbols.unknown.push_back(full_name);
      continue;
    }

    const LineStyle style = FindLineStyle(line_styles, offset);
    const std::string source =
        "Contents/DisplayLists/symbol/" + full_name + "/" + *owner_label;
    const double cosine = std::cos(rotation) * size;
    const double sine = std::sin(rotation) * size;
    const auto place = [&](Vec2 point) {
      return Vec2{origin.x + cosine * point.x - sine * point.y,
                  origin.y + sine * point.x + cosine * point.y};
    };
    for (const SymbolStroke &stroke : shape->strokes)
      symbols.lines.push_back(
          Line2D{place(stroke.start), place(stroke.end), style, source});
    if (shape->radius > 0.0) {
      const Vec2 start =
          place({shape->center.x + shape->radius, shape->center.y});
      symbols.arcs.push_back(
          Arc2D{start, start, place(shape->center), 1.0, style, source});
    }
  }
  return Result<DisplaySymbols>::Ok(std::move(symbols));
}

Result<std::vector<FilledTriangle2D>>
DrawingGeometryReader::ReadDisplayListTriangles(
    std::span<const uint8_t> display_lists,
    std::span<const std::string> all_view_names,
    std::span<const std::string> selected_view_names, double sheet_width_m,
    double sheet_height_m, std::span<const uint32_t> selected_object_ids,
    std::span<const std::string> all_sheet_names,
    std::string_view selected_sheet_name,
    std::span<const uint32_t> hidden_layers) {
  if (!std::isfinite(sheet_width_m) || !std::isfinite(sheet_height_m) ||
      sheet_width_m <= 0.0 || sheet_height_m <= 0.0) {
    return Result<std::vector<FilledTriangle2D>>::Err(
        "DisplayLists triangle reader requires a physical sheet size");
  }
  const auto owners = OwnerFinder::Create(
      display_lists, all_view_names, selected_view_names, selected_object_ids,
      all_sheet_names, selected_sheet_name, hidden_layers);
  if (!owners)
    return Result<std::vector<FilledTriangle2D>>::Ok({});

  const auto line_styles = FindLineStyles(display_lists);
  std::vector<FilledTriangle2D> triangles;
  std::set<std::array<double, 6>> seen;
  for (std::size_t offset = 0;
       offset + kTrianglePayloadBytes <= display_lists.size(); ++offset) {
    if (ReadU32Le(display_lists, offset + 4u) != kTrianglePayload ||
        ReadU32Le(display_lists, offset + 8u) != 1u ||
        ReadU32Le(display_lists, offset + 12u) != 3u ||
        std::find(kTriangleOpcodes.begin(), kTriangleOpcodes.end(),
                  ReadU32Le(display_lists, offset)) == kTriangleOpcodes.end()) {
      continue;
    }
    std::array<Vec2, 3> points;
    bool valid = true;
    for (std::size_t index = 0; index < points.size(); ++index) {
      const std::size_t point = offset + 16u + index * 24u;
      points[index] = {ReadF64Le(display_lists, point),
                       ReadF64Le(display_lists, point + 8u)};
      const double z = ReadF64Le(display_lists, point + 16u);
      valid = valid && IsSheetCoordinate(points[index].x, sheet_width_m) &&
              IsSheetCoordinate(points[index].y, sheet_height_m) &&
              std::isfinite(z) && std::abs(z) <= 1000.0;
    }
    if (!valid)
      continue;
    const auto owner_label = owners->Label(offset);
    if (!owner_label)
      continue;
    if (!seen.insert({points[0].x, points[0].y, points[1].x, points[1].y,
                      points[2].x, points[2].y})
             .second)
      continue;
    triangles.push_back(FilledTriangle2D{
        points, FindLineStyle(line_styles, offset).rgb, 1.0,
        "Contents/DisplayLists/triangle/" + *owner_label});
    offset += kTrianglePayloadBytes - 1u;
  }
  return Result<std::vector<FilledTriangle2D>>::Ok(std::move(triangles));
}

Result<std::vector<TextAnnotation>> DrawingGeometryReader::ReadDisplayListText(
    std::span<const uint8_t> display_lists,
    std::span<const std::string> all_view_names,
    std::span<const std::string> selected_view_names, double sheet_width_m,
    double sheet_height_m, std::span<const uint32_t> selected_object_ids,
    std::span<const std::string> all_sheet_names,
    std::string_view selected_sheet_name,
    std::span<const uint32_t> hidden_layers) {
  if (!std::isfinite(sheet_width_m) || !std::isfinite(sheet_height_m) ||
      sheet_width_m <= 0.0 || sheet_height_m <= 0.0) {
    return Result<std::vector<TextAnnotation>>::Err(
        "DisplayLists text reader requires a physical sheet size");
  }
  const auto owners = OwnerFinder::Create(
      display_lists, all_view_names, selected_view_names, selected_object_ids,
      all_sheet_names, selected_sheet_name, hidden_layers);
  if (!owners)
    return Result<std::vector<TextAnnotation>>::Ok({});
  const std::vector<TextStyleReference> text_styles =
      FindTextStyles(display_lists);

  const auto line_styles = FindLineStyles(display_lists);
  std::vector<TextAnnotation> annotations;
  std::set<std::tuple<std::string, double, double, double, std::string>> seen;
  for (std::size_t offset = 0;
       offset + kTextPrefixBytes <= display_lists.size(); ++offset) {
    if (!IsTextCommand(display_lists, offset))
      continue;
    const auto owner_label = owners->Label(offset);
    if (!owner_label)
      continue;

    const Vec2 origin = {ReadF64Le(display_lists, offset + 8u),
                         ReadF64Le(display_lists, offset + 16u)};
    const double z = ReadF64Le(display_lists, offset + 24u);
    double rotation = ReadF64Le(display_lists, offset + 36u);
    const auto value = ReadUtf16Field(display_lists, offset + 48u);
    if (!value || !IsSheetCoordinate(origin.x, sheet_width_m) ||
        !IsSheetCoordinate(origin.y, sheet_height_m) || !std::isfinite(z) ||
        std::abs(z) > 1000.0 || !std::isfinite(rotation) ||
        std::abs(rotation) > kTwoPi + 1e-6) {
      continue;
    }
    rotation = std::remainder(rotation, kTwoPi);
    if (std::abs(rotation) < 1e-10)
      rotation = 0.0;
    if (!seen.emplace(*value, origin.x, origin.y, rotation, *owner_label)
             .second)
      continue;

    const auto *style = FindTextStyle(text_styles, offset);
    const double height =
        style ? style->height_m : kDefaultDimensionTextHeightM;
    TextAnnotation annotation{
        *value,
        origin,
        rotation,
        height,
        0.0,
        style ? style->font_family : "Century Gothic",
        "Contents/DisplayLists/text/" +
            std::to_string(ReadU32Le(display_lists, offset)) + "/" +
            *owner_label,
        TextAnchor::kStart};
    annotation.rendered_width =
        ReadTextRenderedWidth(display_lists, offset + 48u).value_or(0.0);
    const uint32_t flags = style ? style->flags : 0u;
    annotation.bold = (flags & kBoldFlag) != 0u;
    annotation.italic = (flags & kItalicFlag) != 0u;
    annotation.underline = (flags & kUnderlineFlag) != 0u;
    annotation.rgb = FindLineStyle(line_styles, offset).rgb;
    annotations.push_back(std::move(annotation));
  }
  return Result<std::vector<TextAnnotation>>::Ok(std::move(annotations));
}

Result<std::vector<uint32_t>> DrawingGeometryReader::ReadDisplayObjectIds(
    std::span<const uint8_t> definition,
    std::span<const std::string> sheet_names, std::string_view sheet_name) {
  const std::set<std::string> known_sheets(sheet_names.begin(),
                                           sheet_names.end());
  if (!known_sheets.contains(std::string(sheet_name))) {
    return Result<std::vector<uint32_t>>::Err(
        "Requested sheet is not present in the supplied sheet names");
  }
  const std::vector<ViewReference> sheet_references =
      FindExactReferences(definition, known_sheets);
  if (sheet_references.empty()) {
    return Result<std::vector<uint32_t>>::Ok({});
  }

  std::set<uint32_t> ids;
  constexpr std::array<uint8_t, 6> kDefinitionObjectZeros = {
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  const auto add = [&](std::size_t offset) {
    const uint32_t id = ReadU32Le(definition, offset);
    if (id == 0u || id > 10000000u)
      return;
    const auto owner = std::upper_bound(
        sheet_references.begin(), sheet_references.end(), offset,
        [](std::size_t value, const ViewReference &reference) {
          return value < reference.offset;
        });
    if (owner != sheet_references.begin() &&
        std::prev(owner)->name == sheet_name) {
      ids.insert(id);
    }
  };
  for (const std::size_t offset : FindIdsBeforeLinkedObjects(definition))
    add(offset);
  for (std::size_t offset = 0; offset + 12u <= definition.size(); ++offset) {
    if (!std::equal(
            kDefinitionObjectZeros.begin(), kDefinitionObjectZeros.end(),
            definition.begin() + static_cast<std::ptrdiff_t>(offset + 4u))) {
      continue;
    }
    if (IsObjectSchemaVersion(ReadU16Le(definition, offset + 10u)))
      add(offset);
  }
  return Result<std::vector<uint32_t>>::Ok(
      std::vector<uint32_t>(ids.begin(), ids.end()));
}

} // namespace openswx
