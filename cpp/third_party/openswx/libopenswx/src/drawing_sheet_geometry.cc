// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_area_fill.h"
#include "drawing_broken_view.h"
#include "drawing_detail_outline.h"
#include "drawing_face_edges.h"
#include "drawing_hidden_line_geometry.h"
#include "drawing_section_edges.h"
#include "drawing_section_hatch.h"
#include "openswx/drawing_geometry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <set>
#include <string_view>

#include <pugixml.hpp>

namespace openswx {
namespace {

constexpr double kDisplayListBalloonLabelToleranceM = 0.008;

std::string_view DisplayObjectId(std::string_view source_table) {
  constexpr std::string_view marker = "objID=";
  const std::size_t begin = source_table.find(marker);
  if (begin == std::string_view::npos)
    return {};
  const std::size_t end = source_table.find('/', begin);
  return source_table.substr(begin, end - begin);
}

bool SameText(const TextAnnotation &left, const TextAnnotation &right) {
  return left.text == right.text &&
         std::hypot(left.origin.x - right.origin.x,
                    left.origin.y - right.origin.y) < 1e-7 &&
         std::abs(std::remainder(left.rotation_radians -
                                     right.rotation_radians,
                                 2.0 * std::acos(-1.0))) < 1e-8;
}

// SolidWorks positions a text by the bottom of its character cell. Moves the
// origin up to the baseline, which is where SVG expects it.
void MoveOriginToBaseline(TextAnnotation &text) {
  // The descent of Arial, measured in PDF files that SolidWorks exported.
  constexpr double kDescentToEm = 0.2234;
  constexpr double kCapHeightToEm = 4.0 / 3.0;
  const double descent = text.height * kDescentToEm *
                         (text.height_is_cap_height ? kCapHeightToEm : 1.0);
  text.origin.x -= std::sin(text.rotation_radians) * descent;
  text.origin.y += std::cos(text.rotation_radians) * descent;
}

std::vector<FilledTriangle2D>
FindDisplayListArrowheads(std::span<const Line2D> lines) {
  constexpr double kPointToleranceM = 1e-8;
  constexpr double kMinimumArmLengthM = 5e-4;
  constexpr double kMaximumArmLengthM = 5e-3;
  constexpr double kMinimumBaseWidthM = 2e-4;
  constexpr double kMaximumBaseWidthM = 3e-3;
  std::vector<FilledTriangle2D> triangles;
  std::set<std::tuple<std::string, double, double>> seen;
  const auto same_point = [](Vec2 left, Vec2 right) {
    return std::hypot(left.x - right.x, left.y - right.y) < kPointToleranceM;
  };
  for (std::size_t first = 0; first < lines.size(); ++first) {
    const Line2D &left = lines[first];
    if (!left.source_table.starts_with("Contents/DisplayLists/line/objID=")) {
      continue;
    }
    for (std::size_t second = first + 1u; second < lines.size(); ++second) {
      const Line2D &right = lines[second];
      if (left.source_table != right.source_table)
        continue;
      Vec2 tip;
      Vec2 left_base;
      Vec2 right_base;
      if (same_point(left.start, right.start)) {
        tip = left.start;
        left_base = left.end;
        right_base = right.end;
      } else if (same_point(left.start, right.end)) {
        tip = left.start;
        left_base = left.end;
        right_base = right.start;
      } else if (same_point(left.end, right.start)) {
        tip = left.end;
        left_base = left.start;
        right_base = right.end;
      } else if (same_point(left.end, right.end)) {
        tip = left.end;
        left_base = left.start;
        right_base = right.start;
      } else {
        continue;
      }
      const double left_length =
          std::hypot(left_base.x - tip.x, left_base.y - tip.y);
      const double right_length =
          std::hypot(right_base.x - tip.x, right_base.y - tip.y);
      const double base_width =
          std::hypot(left_base.x - right_base.x, left_base.y - right_base.y);
      if (left_length < kMinimumArmLengthM ||
          left_length > kMaximumArmLengthM ||
          right_length < kMinimumArmLengthM ||
          right_length > kMaximumArmLengthM ||
          base_width < kMinimumBaseWidthM || base_width > kMaximumBaseWidthM) {
        continue;
      }
      const auto point_on_line = [&](Vec2 point, const Line2D &line) {
        const Vec2 direction{line.end.x - line.start.x,
                             line.end.y - line.start.y};
        const double length_squared =
            direction.x * direction.x + direction.y * direction.y;
        if (length_squared <= kPointToleranceM * kPointToleranceM)
          return false;
        const Vec2 offset{point.x - line.start.x, point.y - line.start.y};
        const double cross =
            std::abs(offset.x * direction.y - offset.y * direction.x);
        const double parameter =
            (offset.x * direction.x + offset.y * direction.y) / length_squared;
        return cross <= kPointToleranceM * std::sqrt(length_squared) &&
               parameter >= -kPointToleranceM &&
               parameter <= 1.0 + kPointToleranceM;
      };
      const bool has_outline_base =
          std::any_of(lines.begin(), lines.end(), [&](const Line2D &line) {
            return line.source_table == left.source_table &&
                   point_on_line(left_base, line) &&
                   point_on_line(right_base, line);
          });
      // A third side closes an outlined weld/surface symbol. Only an open pair
      // of short arms is an arrowhead that needs a filled SVG triangle.
      if (has_outline_base)
        continue;
      const double dot = ((left_base.x - tip.x) * (right_base.x - tip.x) +
                          (left_base.y - tip.y) * (right_base.y - tip.y)) /
                         (left_length * right_length);
      // Cached arrowheads are narrow. Wider open V shapes are engineering
      // symbols and must retain their two-line outline.
      if (!std::isfinite(dot) || dot < 0.9)
        continue;
      if (!seen.emplace(left.source_table, tip.x, tip.y).second)
        continue;
      triangles.push_back(FilledTriangle2D{{tip, left_base, right_base},
                                           0x000000u,
                                           1.0,
                                           left.source_table + "/arrowhead"});
    }
  }
  return triangles;
}

constexpr std::array<uint8_t, 5> kObjectNameMarker = {0x09, 0x89, 0xFF, 0xFE,
                                                      0xFF};
constexpr std::array<uint8_t, 3> kUtf16Marker = {0xFF, 0xFE, 0xFF};
constexpr std::array<uint8_t, 4> kClassMarker = {0xFF, 0xFF, 0x01, 0x00};
constexpr std::size_t kMatrixBeforePlacement = 317u;

uint16_t ReadU16Le(std::span<const uint8_t> data, std::size_t offset) {
  return static_cast<uint16_t>(data[offset]) |
         static_cast<uint16_t>(static_cast<uint16_t>(data[offset + 1]) << 8u);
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

std::optional<std::string> ReadUtf16Name(std::span<const uint8_t> data,
                                         std::size_t marker_offset,
                                         std::size_t marker_size) {
  const std::size_t length_offset = marker_offset + marker_size;
  if (length_offset >= data.size())
    return std::nullopt;
  const std::size_t units = data[length_offset];
  const std::size_t start = length_offset + 1u;
  if (units == 0u || units > 127u || start > data.size() ||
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

std::optional<int> FindConfiguredLineWeight(std::span<const uint8_t> definition,
                                            std::string_view category) {
  constexpr std::string_view kLineFontConfigClass = "uiLineFontMgr_c";
  const auto class_position =
      std::search(definition.begin(), definition.end(),
                  kLineFontConfigClass.begin(), kLineFontConfigClass.end());
  if (class_position == definition.end()) return std::nullopt;
  const std::size_t first = static_cast<std::size_t>(
      std::distance(definition.begin(), class_position)) +
                            kLineFontConfigClass.size();
  const std::size_t limit = std::min(definition.size(), first + 16384u);
  for (std::size_t offset = first; offset + 4u <= limit; ++offset) {
    if (!std::equal(kUtf16Marker.begin(), kUtf16Marker.end(),
                    definition.begin() + static_cast<std::ptrdiff_t>(offset))) {
      continue;
    }
    const auto name = ReadUtf16Name(definition, offset, kUtf16Marker.size());
    if (!name || *name != category) continue;
    const std::size_t category_end = offset + 4u + definition[offset + 3u] * 2u;
    const std::size_t style_limit = std::min(limit, category_end + 32u);
    for (std::size_t style_offset = category_end;
         style_offset + 4u <= style_limit; ++style_offset) {
      if (!std::equal(
              kUtf16Marker.begin(), kUtf16Marker.end(),
              definition.begin() + static_cast<std::ptrdiff_t>(style_offset))) {
        continue;
      }
      const auto style_name =
          ReadUtf16Name(definition, style_offset, kUtf16Marker.size());
      if (!style_name) continue;
      const std::size_t style_end =
          style_offset + 4u + definition[style_offset + 3u] * 2u;
      if (style_end + 2u > definition.size()) return std::nullopt;
      const int weight = ReadU16Le(definition, style_end);
      if (weight >= 0 && weight <= 10) return weight;
      return std::nullopt;
    }
  }
  return std::nullopt;
}

struct NamedOffset {
  std::size_t offset = 0;
  std::string name;
  // A view object whose name is not in the list, because the list has the title
  // that the user sees.
  bool renamed = false;
};

std::vector<NamedOffset>
FindKnownViewNames(std::span<const uint8_t> data,
                   const std::set<std::string> &known_names) {
  const auto scan = [&](auto marker) {
    std::vector<NamedOffset> result;
    if (data.size() < marker.size() + 1u)
      return result;
    for (std::size_t offset = 0; offset + marker.size() + 1u <= data.size();
         ++offset) {
      if (!std::equal(marker.begin(), marker.end(),
                      data.begin() + static_cast<std::ptrdiff_t>(offset))) {
        continue;
      }
      auto name = ReadUtf16Name(data, offset, marker.size());
      if (name && known_names.contains(*name)) {
        result.push_back({offset, std::move(*name)});
      }
      offset += marker.size() - 1u;
    }
    return result;
  };

  // Current files tag object names with 09 89 before the common UTF-16
  // marker. SolidWorks 19000 stores the same length-prefixed names without
  // that object prefix. Only use the broader scan when no current marker was
  // found, so references elsewhere in newer object payloads cannot steal
  // ownership from a confirmed object name.
  auto result = scan(kObjectNameMarker);
  return result.empty() ? scan(kUtf16Marker) : result;
}

bool IsSectionAssemblyName(std::string_view name) {
  constexpr std::string_view kMarker = "-SectionAssembly-";
  const std::size_t marker = name.rfind(kMarker);
  return marker != std::string_view::npos &&
         marker + kMarker.size() < name.size() &&
         std::all_of(
             name.begin() +
                 static_cast<std::ptrdiff_t>(marker + kMarker.size()),
             name.end(),
             [](char character) {
               return character >= '0' && character <= '9';
             });
}

// The name of a view object without its number, such as "Drawing View".
std::string_view ViewNameStem(std::string_view name) {
  const std::size_t end = name.find_last_not_of("0123456789");
  return end == std::string_view::npos || end + 1u == name.size()
             ? std::string_view{}
             : name.substr(0u, end + 1u);
}

// Finds the objects of the known views. Leaves out mere references to a view
// and adds the views that the list has under another name, such as the title of
// a section view.
std::vector<NamedOffset>
FindViewObjects(std::span<const uint8_t> data,
                const std::set<std::string> &known_names) {
  std::vector<NamedOffset> names = FindKnownViewNames(data, known_names);
  // The class token before the name tells an object from most references.
  const auto token = [&](std::size_t name_offset) {
    return name_offset < 2u ? uint16_t{0} : ReadU16Le(data, name_offset - 2u);
  };
  const auto marker = [&](const NamedOffset &item) {
    return data[item.offset] == kObjectNameMarker[0] ? item.offset + 2u
                                                     : item.offset;
  };
  std::map<std::string, std::size_t, std::less<>> last;
  for (const NamedOffset &item : names) {
    if (!ViewNameStem(item.name).empty() && !IsSectionAssemblyName(item.name))
      last[item.name] = marker(item);
  }
  std::map<uint16_t, std::size_t> tokens;
  std::set<std::string, std::less<>> stems;
  for (const auto &[name, offset] : last) {
    ++tokens[token(offset)];
    stems.emplace(ViewNameStem(name));
  }
  const auto common = std::max_element(
      tokens.begin(), tokens.end(), [](const auto &left, const auto &right) {
        return left.second < right.second;
      });
  if (common == tokens.end() || (common->first & 0x8000u) == 0u)
    return names;
  const uint16_t view_token = common->first;

  for (std::size_t offset = 2u;
       offset + kUtf16Marker.size() + 1u <= data.size(); ++offset) {
    if (token(offset) != view_token ||
        !std::equal(kUtf16Marker.begin(), kUtf16Marker.end(),
                    data.begin() + static_cast<std::ptrdiff_t>(offset)))
      continue;
    auto name = ReadUtf16Name(data, offset, kUtf16Marker.size());
    if (!name || IsSectionAssemblyName(*name) ||
        !stems.contains(ViewNameStem(*name)))
      continue;
    last[*name] = offset;
    if (!known_names.contains(*name))
      names.push_back({offset, std::move(*name), true});
  }
  // The object of a view follows all references with the same token.
  std::erase_if(names, [&](const NamedOffset &item) {
    const auto object = last.find(item.name);
    return object != last.end() && token(object->second) == view_token &&
           marker(item) != object->second;
  });
  std::sort(names.begin(), names.end(),
            [](const NamedOffset &left, const NamedOffset &right) {
              return left.offset < right.offset;
            });
  return names;
}

std::vector<NamedOffset>
FindDrawingSheetObjects(std::span<const uint8_t> definition,
                        std::span<const std::string> sheet_names) {
  constexpr std::string_view kSheetClass = "moDrSheet";
  const std::set<std::string> known_sheets(sheet_names.begin(),
                                           sheet_names.end());
  std::optional<std::array<uint8_t, 2>> sheet_token;
  for (std::size_t offset = 0;
       offset + kClassMarker.size() + 2u + kSheetClass.size() + 2u <=
       definition.size();
       ++offset) {
    if (!std::equal(kClassMarker.begin(), kClassMarker.end(),
                    definition.begin() + static_cast<std::ptrdiff_t>(offset))) {
      continue;
    }
    const uint16_t length = ReadU16Le(definition, offset + kClassMarker.size());
    const std::size_t name_offset = offset + kClassMarker.size() + 2u;
    if (length != kSheetClass.size() ||
        !std::equal(kSheetClass.begin(), kSheetClass.end(),
                    definition.begin() +
                        static_cast<std::ptrdiff_t>(name_offset))) {
      continue;
    }
    sheet_token = {definition[name_offset + length],
                   definition[name_offset + length + 1u]};
    break;
  }
  if (!sheet_token)
    return {};

  std::vector<NamedOffset> sheets;
  for (std::size_t offset = 0;
       offset + sheet_token->size() + kUtf16Marker.size() + 1u <=
       definition.size();
       ++offset) {
    if (!std::equal(sheet_token->begin(), sheet_token->end(),
                    definition.begin() + static_cast<std::ptrdiff_t>(offset))) {
      continue;
    }
    const std::size_t name_offset = offset + sheet_token->size();
    auto name = ReadUtf16Name(definition, name_offset, kUtf16Marker.size());
    if (name && known_sheets.contains(*name))
      sheets.push_back({name_offset, std::move(*name)});
  }
  return sheets;
}

std::optional<std::pair<std::size_t, std::size_t>>
FindDrawingSheetRange(std::span<const uint8_t> definition,
                      std::span<const std::string> sheet_names,
                      std::string_view sheet_name) {
  const std::vector<NamedOffset> sheets =
      FindDrawingSheetObjects(definition, sheet_names);
  const auto selected = std::find_if(
      sheets.rbegin(), sheets.rend(),
      [&](const NamedOffset &item) { return item.name == sheet_name; });
  if (selected == sheets.rend())
    return std::nullopt;
  const auto following =
      std::find_if(selected.base(), sheets.end(), [&](const NamedOffset &item) {
        return item.name != sheet_name;
      });
  return std::pair{selected->offset, following == sheets.end()
                                         ? definition.size()
                                         : following->offset};
}

std::vector<std::string>
FindSectionAssemblyNames(std::span<const uint8_t> definition,
                         std::span<const std::string> sheet_names,
                         std::string_view sheet_name) {
  const auto range = FindDrawingSheetRange(definition, sheet_names, sheet_name);
  if (!range)
    return {};
  std::vector<std::string> names;
  for (std::size_t offset = range->first;
       offset + kUtf16Marker.size() + 1u <= range->second; ++offset) {
    if (!std::equal(kUtf16Marker.begin(), kUtf16Marker.end(),
                    definition.begin() + static_cast<std::ptrdiff_t>(offset))) {
      continue;
    }
    auto name = ReadUtf16Name(definition, offset, kUtf16Marker.size());
    if (name && IsSectionAssemblyName(*name) &&
        std::find(names.begin(), names.end(), *name) == names.end()) {
      names.push_back(std::move(*name));
    }
    offset += kUtf16Marker.size() - 1u;
  }
  return names;
}

bool IsPlacementRecord(std::span<const uint8_t> data, std::size_t offset,
                       std::array<double, 11> &values) {
  if (offset > data.size() || data.size() - offset < 88u)
    return false;
  for (std::size_t index = 0; index < values.size(); ++index) {
    values[index] = ReadF64Le(data, offset + index * 8u);
  }
  if (!std::all_of(values.begin(), values.begin() + 10,
                   [](double value) { return std::isfinite(value); }) ||
      !std::isfinite(values[10]) || std::abs(values[10]) > 1e-12) {
    return false;
  }
  // The clip rectangle is normally inset from the displayed view bounds, but
  // cropped/detail views may use a different inset on each side.  The final
  // two coordinates are a serialized view reference point whose exact role
  // is still unresolved, not necessarily the rectangle midpoint (and they
  // may even lie outside the displayed bounds).
  if (values[0] >= values[2] || values[1] >= values[3] ||
      values[4] >= values[6] || values[5] >= values[7]) {
    return false;
  }
  // Some views have no inset at all.
  if (std::equal(values.begin(), values.begin() + 4, values.begin() + 4))
    return true;
  // An annotation of a view can be anywhere on the sheet and widens the outer
  // bounds. The largest sheet is 1189 mm wide.
  constexpr double kMaximumInsetM = 1.2;
  const std::array<double, 4> insets = {
      values[4] - values[0], values[5] - values[1], values[2] - values[6],
      values[3] - values[7]};
  return std::all_of(insets.begin(), insets.end(), [](double value) {
    return value >= 0.0001 && value <= kMaximumInsetM;
  });
}

double ColumnDot(const std::array<double, 9> &matrix, std::size_t column,
                 Vec3 point) {
  return matrix[column] * point.x + matrix[column + 3u] * point.y +
         matrix[column + 6u] * point.z;
}

/// The display mode follows the placement after a few optional fields. It is
/// found by the constant bytes behind it: a mode and three more 16-bit fields,
/// then 02 00 00 00 00 00 FF FF FF FF. The last field is 0 for shaded views
/// without edges.
void ReadDisplayMode(std::span<const uint8_t> data, std::size_t offset,
                     DrawingViewPlacement &placement) {
  constexpr std::array<uint8_t, 10> kAfterMode = {2, 0, 0, 0, 0, 0, 0xFF, 0xFF,
                                                  0xFF, 0xFF};
  constexpr std::size_t kModeBytes = 8u;
  constexpr std::size_t kSearchBytes = 1024u;
  const std::size_t end = std::min(data.size(), offset + kSearchBytes);
  for (; offset + kModeBytes + kAfterMode.size() <= end; ++offset) {
    const uint16_t mode = ReadU16Le(data, offset);
    if (mode > 3u || ReadU16Le(data, offset + 2u) > 1u ||
        ReadU16Le(data, offset + 6u) > 1u ||
        !std::equal(kAfterMode.begin(), kAfterMode.end(),
                    data.begin() +
                        static_cast<std::ptrdiff_t>(offset + kModeBytes)))
      continue;
    placement.display_mode = static_cast<DrawingDisplayMode>(mode);
    placement.shaded_without_edges =
        placement.display_mode == DrawingDisplayMode::kShaded &&
        ReadU16Le(data, offset + 6u) == 0u;
    return;
  }
}

bool ValidMatrix(const std::array<double, 9> &matrix) {
  for (std::size_t row = 0; row < 3u; ++row) {
    double norm = 0.0;
    for (std::size_t column = 0; column < 3u; ++column) {
      const double value = matrix[row * 3u + column];
      if (!std::isfinite(value))
        return false;
      norm += value * value;
    }
    if (std::abs(norm - 1.0) > 1e-8)
      return false;
  }
  for (std::size_t left = 0; left < 3u; ++left) {
    for (std::size_t right = left + 1u; right < 3u; ++right) {
      double dot = 0.0;
      for (std::size_t column = 0; column < 3u; ++column) {
        dot += matrix[left * 3u + column] * matrix[right * 3u + column];
      }
      if (std::abs(dot) > 1e-8)
        return false;
    }
  }
  return true;
}

bool ClipLine(Rect2 rectangle, Vec2 &start, Vec2 &end) {
  // The outline of a view often lies on its clip rectangle. Rounding must not
  // move it outside.
  constexpr double kTolerance = 1e-9;
  const double dx = end.x - start.x;
  const double dy = end.y - start.y;
  const std::array<double, 4> p = {-dx, dx, -dy, dy};
  const std::array<double, 4> q = {
      start.x - rectangle.min.x + kTolerance,
      rectangle.max.x - start.x + kTolerance,
      start.y - rectangle.min.y + kTolerance,
      rectangle.max.y - start.y + kTolerance};
  double first = 0.0;
  double last = 1.0;
  for (std::size_t index = 0; index < p.size(); ++index) {
    if (std::abs(p[index]) < 1e-15) {
      if (q[index] < 0.0)
        return false;
      continue;
    }
    const double ratio = q[index] / p[index];
    if (p[index] < 0.0) {
      first = std::max(first, ratio);
    } else {
      last = std::min(last, ratio);
    }
    if (first > last)
      return false;
  }
  const Vec2 original = start;
  const auto at = [&](double ratio) {
    return Vec2{std::clamp(original.x + ratio * dx, rectangle.min.x,
                           rectangle.max.x),
                std::clamp(original.y + ratio * dy, rectangle.min.y,
                           rectangle.max.y)};
  };
  start = at(first);
  end = at(last);
  return true;
}

bool IsInEllipse(Rect2 bounds, Vec2 point) {
  const double x = (2.0 * point.x - bounds.min.x - bounds.max.x) /
                   (bounds.max.x - bounds.min.x);
  const double y = (2.0 * point.y - bounds.min.y - bounds.max.y) /
                   (bounds.max.y - bounds.min.y);
  return x * x + y * y <= 1.0;
}

// Clips a line to the ellipse in the bounds.
bool ClipLineToEllipse(Rect2 bounds, Vec2 &start, Vec2 &end) {
  const Vec2 center{(bounds.min.x + bounds.max.x) / 2.0,
                    (bounds.min.y + bounds.max.y) / 2.0};
  const Vec2 radius{(bounds.max.x - bounds.min.x) / 2.0,
                    (bounds.max.y - bounds.min.y) / 2.0};
  const Vec2 from{(start.x - center.x) / radius.x,
                  (start.y - center.y) / radius.y};
  const Vec2 step{(end.x - start.x) / radius.x, (end.y - start.y) / radius.y};
  const double a = step.x * step.x + step.y * step.y;
  const double b = from.x * step.x + from.y * step.y;
  const double c = from.x * from.x + from.y * from.y - 1.0;
  if (a == 0.0)
    return c <= 0.0;
  const double discriminant = b * b - a * c;
  if (discriminant <= 0.0)
    return false;
  const double root = std::sqrt(discriminant);
  const double first = std::max(0.0, (-b - root) / a);
  const double last = std::min(1.0, (-b + root) / a);
  if (first >= last)
    return false;
  const Vec2 origin = start;
  const Vec2 delta{end.x - start.x, end.y - start.y};
  if (first > 0.0)
    start = {origin.x + first * delta.x, origin.y + first * delta.y};
  if (last < 1.0)
    end = {origin.x + last * delta.x, origin.y + last * delta.y};
  return true;
}

bool ClipToView(const DrawingViewPlacement &placement, Vec2 &start, Vec2 &end) {
  return placement.round_clip
             ? ClipLineToEllipse(placement.clip_bounds, start, end)
             : ClipLine(placement.clip_bounds, start, end);
}

struct Bounds3 {
  Vec3 min;
  Vec3 max;
  bool valid = false;
};

void ExtendBounds(Bounds3 &bounds, Vec3 point) {
  if (!bounds.valid) {
    bounds.min = point;
    bounds.max = point;
    bounds.valid = true;
    return;
  }
  bounds.min.x = std::min(bounds.min.x, point.x);
  bounds.min.y = std::min(bounds.min.y, point.y);
  bounds.min.z = std::min(bounds.min.z, point.z);
  bounds.max.x = std::max(bounds.max.x, point.x);
  bounds.max.y = std::max(bounds.max.y, point.y);
  bounds.max.z = std::max(bounds.max.z, point.z);
}

/// The components of one state of an assembly. The same assembly is stored
/// again for views with another configuration.
struct AssemblyState {
  std::string_view name;
  std::set<std::string_view> names;
  std::vector<const DrawingComponent *> components;
};

std::vector<AssemblyState>
GroupComponents(std::span<const DrawingComponent> components) {
  std::vector<AssemblyState> states;
  for (const DrawingComponent &component : components) {
    // The top assembly follows the first component of the path.
    std::string_view top = component.name;
    top = top.substr(0u, top.find('/'));
    top.remove_prefix(top.find('@') + 1u);
    if (states.empty() || states.back().name != top ||
        states.back().names.contains(component.name))
      states.push_back({top, {}, {}});
    states.back().names.insert(component.name);
    states.back().components.push_back(&component);
  }
  return states;
}

FaceTessellation Placed(const FaceTessellation &face,
                        const DrawingComponent &component) {
  FaceTessellation out = face;
  if (component.material)
    out.material = component.material;
  const auto &m = component.rotation;
  const auto turn = [&m](Vec3 p) {
    return Vec3{p.x * m[0] + p.y * m[3] + p.z * m[6],
                p.x * m[1] + p.y * m[4] + p.z * m[7],
                p.x * m[2] + p.y * m[5] + p.z * m[8]};
  };
  for (Vec3 &vertex : out.vertices) {
    const Vec3 p = turn(vertex);
    vertex = {p.x * component.scale + component.translation.x,
              p.y * component.scale + component.translation.y,
              p.z * component.scale + component.translation.z};
  }
  for (Vec3 &normal : out.normals)
    normal = turn(normal);
  const double determinant = m[0] * (m[4] * m[8] - m[5] * m[7]) -
                             m[1] * (m[3] * m[8] - m[5] * m[6]) +
                             m[2] * (m[3] * m[7] - m[4] * m[6]);
  if (determinant < 0.0) {
    for (auto &triangle : out.triangles)
      std::swap(triangle[1], triangle[2]);
  }
  return out;
}

using Channels = std::array<double, 3>;

/// The colour of a point as SolidWorks shows it in shaded views: the model of
/// OpenGL for an observer far away, without attenuation. The lights belong to
/// the view, `normal` is a unit vector in the view.
Channels Illuminate(const DrawingMaterial &material, Vec3 normal,
                    std::span<const DrawingSceneLight> lights) {
  constexpr double kGreatestExponent = 128.0;
  Channels out{};
  const auto channel = [](uint32_t rgb, std::size_t index) {
    return static_cast<double>((rgb >> (16u - 8u * index)) & 0xFFu) / 255.0;
  };
  for (std::size_t index = 0; index < out.size(); ++index)
    out[index] = material.emission * channel(material.rgb, index);
  for (const DrawingSceneLight &light : lights) {
    if (!light.enabled)
      continue;
    double facing = 0.0;
    double highlight = 0.0;
    if (light.kind == DrawingLightKind::kDirectional) {
      Vec3 d = light.direction;
      const double length = std::hypot(d.x, d.y, d.z);
      if (!(length > 0.0))
        continue;
      d = {d.x / length, d.y / length, d.z / length};
      facing = std::max(0.0, normal.x * d.x + normal.y * d.y + normal.z * d.z);
      const Vec3 half{d.x, d.y, d.z + 1.0};
      const double size = std::hypot(half.x, half.y, half.z);
      if (facing > 0.0 && size > 0.0) {
        const double cosine =
            (normal.x * half.x + normal.y * half.y + normal.z * half.z) / size;
        highlight = std::pow(std::max(0.0, cosine),
                             material.shininess * kGreatestExponent);
      }
    }
    for (std::size_t index = 0; index < out.size(); ++index) {
      const double base = channel(material.rgb, index);
      // Only the first factor of ambient lights is used.
      const double diffuse = light.ambient * material.ambient +
                             light.diffuse * material.diffuse * facing;
      out[index] +=
          channel(light.rgb, index) *
          (base * diffuse + light.specular * material.specular * highlight);
    }
  }
  return out;
}

double BoundsMismatch(const Bounds3 &left, const Bounds3 &right) {
  if (!left.valid || !right.valid)
    return std::numeric_limits<double>::infinity();
  return std::abs(left.min.x - right.min.x) +
         std::abs(left.min.y - right.min.y) +
         std::abs(left.min.z - right.min.z) +
         std::abs(left.max.x - right.max.x) +
         std::abs(left.max.y - right.max.y) +
         std::abs(left.max.z - right.max.z);
}

/// The faces of the components that a view of an assembly shows, at their place
/// in the assembly. Nothing if the view does not show a stored assembly.
std::optional<std::vector<FaceTessellation>>
FacesForAssemblyView(std::span<const FaceTessellation> faces,
                     std::span<const DrawingComponent> components,
                     const CachedDrawingView &view) {
  if (components.empty())
    return std::nullopt;
  std::map<uint64_t, std::vector<const FaceTessellation *>> groups;
  for (const FaceTessellation &face : faces)
    groups[face.source_group_offset].push_back(&face);
  // Later components of the same model refer to the faces of the first one.
  std::map<std::pair<std::string_view, std::string_view>, uint64_t> meshes;
  std::map<const DrawingComponent *, uint64_t> mesh_of;
  for (const DrawingComponent &component : components) {
    const std::pair<std::string_view, std::string_view> model{
        component.referenced_document, component.configuration};
    if (groups.contains(component.source_group_offset))
      meshes[model] = component.source_group_offset;
    if (const auto mesh = meshes.find(model); mesh != meshes.end())
      mesh_of.emplace(&component, mesh->second);
  }

  Bounds3 view_bounds;
  for (const Line3D &line : view.source_lines) {
    ExtendBounds(view_bounds, line.start);
    ExtendBounds(view_bounds, line.end);
  }
  const std::set<std::string_view> shown(view.components.begin(),
                                         view.components.end());
  std::optional<std::vector<FaceTessellation>> best;
  std::size_t best_count = 0u;
  double best_mismatch = std::numeric_limits<double>::infinity();
  for (const AssemblyState &state : GroupComponents(components)) {
    std::vector<FaceTessellation> placed;
    Bounds3 bounds;
    std::size_t count = 0u;
    for (const DrawingComponent *component : state.components) {
      const auto mesh = mesh_of.find(component);
      if (mesh == mesh_of.end() || !shown.contains(component->name))
        continue;
      ++count;
      for (const FaceTessellation *face : groups[mesh->second]) {
        placed.push_back(Placed(*face, *component));
        for (const Vec3 vertex : placed.back().vertices)
          ExtendBounds(bounds, vertex);
      }
    }
    const double mismatch = BoundsMismatch(bounds, view_bounds);
    if (count == 0u || count < best_count ||
        (count == best_count && !(mismatch < best_mismatch)))
      continue;
    best = std::move(placed);
    best_count = count;
    best_mismatch = mismatch;
  }
  return best;
}

std::vector<FaceTessellation>
FacesForView(std::span<const FaceTessellation> faces,
             const CachedDrawingView &view,
             std::span<const CachedDrawingView> all_views) {
  const auto references_document = [](std::string_view reference,
                                      std::string_view document) {
    if (reference.size() < document.size() ||
        !std::equal(document.begin(), document.end(), reference.begin(),
                    [](char left, char right) {
                      const auto lower = [](char value) {
                        return value >= 'A' && value <= 'Z'
                                   ? static_cast<char>(value - 'A' + 'a')
                                   : value;
                      };
                      return lower(left) == lower(right);
                    })) {
      return false;
    }
    const std::string_view suffix = reference.substr(document.size());
    return suffix.empty() ||
           (suffix.size() > 1u && suffix.front() == '-' &&
            std::all_of(suffix.begin() + 1u, suffix.end(), [](char value) {
              return value >= '0' && value <= '9';
            }));
  };

  const bool has_document_ownership =
      std::any_of(faces.begin(), faces.end(), [](const FaceTessellation &face) {
        return !face.referenced_document.empty();
      });
  if (has_document_ownership) {
    std::vector<FaceTessellation> selected;
    selected.reserve(faces.size());
    for (const FaceTessellation &face : faces) {
      if (references_document(view.referenced_document,
                              face.referenced_document)) {
        selected.push_back(face);
      }
    }
    if (selected.empty())
      return selected;

    // One uoTempFaceTessData_c declaration can contain several complete
    // model-reference groups for different drawing views/configurations. The
    // document stem alone therefore does not establish ownership. Select the
    // group whose model-space envelope best matches this view's active edge
    // cache; retaining every same-document group mixes section/configuration
    // faces into shaded views.
    std::map<uint64_t, Bounds3> group_bounds;
    for (const FaceTessellation &face : selected) {
      for (const Vec3 vertex : face.vertices)
        ExtendBounds(group_bounds[face.source_group_offset], vertex);
    }
    if (group_bounds.size() > 1u) {
      Bounds3 view_bounds;
      for (const Line3D &line : view.source_lines) {
        ExtendBounds(view_bounds, line.start);
        ExtendBounds(view_bounds, line.end);
      }
      const auto mismatch = [&](const Bounds3 &bounds) {
        if (!bounds.valid || !view_bounds.valid)
          return std::numeric_limits<double>::infinity();
        return std::abs(bounds.min.x - view_bounds.min.x) +
               std::abs(bounds.min.y - view_bounds.min.y) +
               std::abs(bounds.min.z - view_bounds.min.z) +
               std::abs(bounds.max.x - view_bounds.max.x) +
               std::abs(bounds.max.y - view_bounds.max.y) +
               std::abs(bounds.max.z - view_bounds.max.z);
      };
      uint64_t best_group = group_bounds.begin()->first;
      double best_mismatch = std::numeric_limits<double>::infinity();
      for (const auto &[group, bounds] : group_bounds) {
        const double candidate = mismatch(bounds);
        if (candidate < best_mismatch) {
          best_mismatch = candidate;
          best_group = group;
        }
      }
      selected.erase(
          std::remove_if(selected.begin(), selected.end(),
                         [&](const FaceTessellation &face) {
                           return face.source_group_offset != best_group;
                         }),
          selected.end());
    }

    // A document may occur in several drawing views with different
    // configurations. VBLists stores the model path on the tessellation but
    // not the view's numeric instance suffix. Resolve that ambiguity by the
    // aggregate model-space envelope: views of the same configuration have
    // the same envelope apart from small omissions in the cached edge list.
    const std::string &document = selected.front().referenced_document;
    const std::size_t sibling_count = std::count_if(
        all_views.begin(), all_views.end(), [&](const CachedDrawingView &item) {
          return references_document(item.referenced_document, document);
        });
    if (sibling_count > 1u && selected.size() >= 16u) {
      Bounds3 face_bounds;
      for (const FaceTessellation &face : selected) {
        for (const Vec3 vertex : face.vertices)
          ExtendBounds(face_bounds, vertex);
      }
      const auto bounds_for_view = [](const CachedDrawingView &item) {
        Bounds3 bounds;
        for (const Line3D &line : item.source_lines) {
          ExtendBounds(bounds, line.start);
          ExtendBounds(bounds, line.end);
        }
        return bounds;
      };
      const auto mismatch = [&](const Bounds3 &bounds) {
        if (!bounds.valid || !face_bounds.valid) {
          return std::numeric_limits<double>::infinity();
        }
        return std::abs(bounds.min.x - face_bounds.min.x) +
               std::abs(bounds.min.y - face_bounds.min.y) +
               std::abs(bounds.min.z - face_bounds.min.z) +
               std::abs(bounds.max.x - face_bounds.max.x) +
               std::abs(bounds.max.y - face_bounds.max.y) +
               std::abs(bounds.max.z - face_bounds.max.z);
      };
      double best_mismatch = std::numeric_limits<double>::infinity();
      for (const CachedDrawingView &item : all_views) {
        if (references_document(item.referenced_document, document)) {
          best_mismatch =
              std::min(best_mismatch, mismatch(bounds_for_view(item)));
        }
      }
      const double extent = std::max({face_bounds.max.x - face_bounds.min.x,
                                      face_bounds.max.y - face_bounds.min.y,
                                      face_bounds.max.z - face_bounds.min.z});
      const double configuration_tolerance = std::max(1e-6, extent * 0.005);
      if (mismatch(bounds_for_view(view)) >
          best_mismatch + configuration_tolerance) {
        // A small tail of alternate/cache coordinates can stretch the raw
        // edge envelope far beyond the actual model (item 8556/List2 has 28
        // such lines among 3683). Do not discard an otherwise matching face
        // group when it contains the overwhelming majority of complete
        // source edges. This keeps the configuration guard for genuinely
        // different smaller views while allowing HLR to classify the main
        // drawing view.
        const auto inside_face_bounds = [&](Vec3 point) {
          return point.x >= face_bounds.min.x - configuration_tolerance &&
                 point.x <= face_bounds.max.x + configuration_tolerance &&
                 point.y >= face_bounds.min.y - configuration_tolerance &&
                 point.y <= face_bounds.max.y + configuration_tolerance &&
                 point.z >= face_bounds.min.z - configuration_tolerance &&
                 point.z <= face_bounds.max.z + configuration_tolerance;
        };
        const std::size_t contained_edges = std::count_if(
            view.source_lines.begin(), view.source_lines.end(),
            [&](const Line3D &line) {
              return inside_face_bounds(line.start) &&
                     inside_face_bounds(line.end);
            });
        constexpr double kDominantEdgeCoverage = 0.98;
        Bounds3 contained_bounds;
        for (const Line3D &line : view.source_lines) {
          if (inside_face_bounds(line.start) &&
              inside_face_bounds(line.end)) {
            ExtendBounds(contained_bounds, line.start);
            ExtendBounds(contained_bounds, line.end);
          }
        }
        constexpr double kMaximumContainedBoundsMismatch = 3.5;
        if (static_cast<double>(contained_edges) <
            static_cast<double>(view.source_lines.size()) *
                kDominantEdgeCoverage ||
            mismatch(contained_bounds) >
                configuration_tolerance * kMaximumContainedBoundsMismatch) {
          return {};
        }
      }
    }
    return selected;
  }

  Bounds3 view_bounds;
  for (const Line3D &line : view.source_lines) {
    ExtendBounds(view_bounds, line.start);
    ExtendBounds(view_bounds, line.end);
  }
  if (!view_bounds.valid)
    return {};

  const double extent = std::max({view_bounds.max.x - view_bounds.min.x,
                                  view_bounds.max.y - view_bounds.min.y,
                                  view_bounds.max.z - view_bounds.min.z});
  const double tolerance = std::max(1e-9, extent * 1e-6);
  const auto overlaps = [&](double face_min, double face_max, double view_min,
                            double view_max) {
    return face_max + tolerance >= view_min && face_min - tolerance <= view_max;
  };

  std::vector<FaceTessellation> selected;
  selected.reserve(faces.size());
  for (const FaceTessellation &face : faces) {
    Bounds3 face_bounds;
    for (const Vec3 &vertex : face.vertices) {
      ExtendBounds(face_bounds, vertex);
    }
    if (!face_bounds.valid ||
        !overlaps(face_bounds.min.x, face_bounds.max.x, view_bounds.min.x,
                  view_bounds.max.x) ||
        !overlaps(face_bounds.min.y, face_bounds.max.y, view_bounds.min.y,
                  view_bounds.max.y) ||
        !overlaps(face_bounds.min.z, face_bounds.max.z, view_bounds.min.z,
                  view_bounds.max.z)) {
      continue;
    }
    selected.push_back(face);
  }
  return selected;
}

struct KeywordViews {
  std::string sheet_name;
  std::vector<std::string> sheet_names;
  std::set<std::string> all;
  std::vector<std::string> selected;
  std::map<std::string, std::string> documents;
  std::map<std::string, std::string> configurations;
};

std::optional<KeywordViews> ParseKeywordViews(std::span<const uint8_t> xml,
                                              std::string_view sheet_name) {
  const auto start = std::find(xml.begin(), xml.end(), uint8_t{'<'});
  if (start == xml.end())
    return std::nullopt;
  pugi::xml_document document;
  if (!document.load_buffer(&*start,
                            static_cast<std::size_t>(xml.end() - start))) {
    return std::nullopt;
  }
  KeywordViews result;
  bool found_sheet = false;
  for (const pugi::xml_node sheet :
       document.document_element().children("Sheet")) {
    // A drawing template or empty drawing has a real sheet but no model view.
    // SolidWorks also serializes a separate sheet-format node; keep excluding
    // that node while accepting Type="List" sheets with zero View children.
    const std::string_view type = sheet.attribute("Type").as_string();
    const bool real_sheet =
        type == "List" || type == "Sheet" || type == "Blatt";
    if (!real_sheet)
      continue;
    const std::string current_name = sheet.attribute("Name").as_string();
    result.sheet_names.push_back(current_name);
    const bool selected =
        current_name == sheet_name || (sheet_name.empty() && !found_sheet);
    found_sheet = found_sheet || selected;
    if (selected)
      result.sheet_name = current_name;
    for (const pugi::xml_node view : sheet.children("View")) {
      const std::string name = view.attribute("Name").as_string();
      if (name.empty())
        continue;
      result.all.insert(name);
      const std::string configuration =
          view.attribute("Description").as_string();
      if (!configuration.empty())
        result.configurations.emplace(name, configuration);
      std::string referenced_document = view.child_value();
      const auto begin = referenced_document.find_first_not_of(" \t\r\n");
      if (begin != std::string::npos) {
        referenced_document = referenced_document.substr(
            begin,
            referenced_document.find_last_not_of(" \t\r\n") - begin + 1u);
        const auto separator = referenced_document.find_last_of("/\\");
        if (separator != std::string::npos)
          referenced_document.erase(0u, separator + 1u);
        const auto extension = referenced_document.find_last_of('.');
        if (extension != std::string::npos)
          referenced_document.resize(extension);
        result.documents.emplace(name, std::move(referenced_document));
      }
      if (selected)
        result.selected.push_back(name);
    }
  }
  if (!found_sheet)
    return std::nullopt;
  return result;
}

// The bucket direction is the third row of the matrix, also where the third
// column differs from it.
bool MatchesScaleAndDirection(const DrawingViewPlacement &placement,
                              const CachedDrawingView &bucket) {
  const auto &m = placement.model_to_view;
  return !bucket.source_lines.empty() &&
         std::abs(placement.scale * bucket.scale_denominator - 1.0) < 1e-7 &&
         std::hypot(m[6] - bucket.direction.x, m[7] - bucket.direction.y,
                    m[8] - bucket.direction.z) < 1e-7;
}

bool MatchesViewSignature(const DrawingViewPlacement &placement,
                          const CachedDrawingView &bucket) {
  if (!MatchesScaleAndDirection(placement, bucket))
    return false;
  const auto inside = [&](Vec3 point) {
    const double x =
        placement.scale * ColumnDot(placement.model_to_view, 0u, point) +
        placement.translation.x;
    const double y =
        placement.scale * ColumnDot(placement.model_to_view, 1u, point) +
        placement.translation.y;
    constexpr double tolerance = 1e-6;
    return x >= placement.outer_bounds.min.x - tolerance &&
           x <= placement.outer_bounds.max.x + tolerance &&
           y >= placement.outer_bounds.min.y - tolerance &&
           y <= placement.outer_bounds.max.y + tolerance;
  };
  const auto contained =
      std::count_if(bucket.source_lines.begin(), bucket.source_lines.end(),
                    [&](const Line3D &line) {
                      return inside(line.start) && inside(line.end);
                    });
  return static_cast<double>(contained) >=
         0.98 * static_cast<double>(bucket.source_lines.size());
}

// Whether the bounds in the model, projected into the view, fill the clip
// rectangle. SolidWorks sizes the view in this way.
bool FillsClipBounds(const DrawingViewPlacement &placement,
                     const Bounds3 &model, double tolerance) {
  if (!model.valid)
    return false;
  const Vec3 &low = model.min, &high = model.max;
  Rect2 bounds{{1e9, 1e9}, {-1e9, -1e9}};
  for (unsigned corner = 0u; corner < 8u; ++corner) {
    const Vec3 point = {(corner & 1u) != 0u ? high.x : low.x,
                        (corner & 2u) != 0u ? high.y : low.y,
                        (corner & 4u) != 0u ? high.z : low.z};
    const double x =
        placement.scale * ColumnDot(placement.model_to_view, 0u, point) +
        placement.translation.x;
    const double y =
        placement.scale * ColumnDot(placement.model_to_view, 1u, point) +
        placement.translation.y;
    bounds.min = {std::min(bounds.min.x, x), std::min(bounds.min.y, y)};
    bounds.max = {std::max(bounds.max.x, x), std::max(bounds.max.y, y)};
  }
  const Rect2 &clip = placement.clip_bounds;
  return std::abs(bounds.min.x - clip.min.x) < tolerance &&
         std::abs(bounds.min.y - clip.min.y) < tolerance &&
         std::abs(bounds.max.x - clip.max.x) < tolerance &&
         std::abs(bounds.max.y - clip.max.y) < tolerance;
}

bool FillsClipBounds(const DrawingViewPlacement &placement,
                     const CachedDrawingView &bucket) {
  Bounds3 bounds;
  for (const Line3D &line : bucket.source_lines) {
    ExtendBounds(bounds, line.start);
    ExtendBounds(bounds, line.end);
  }
  return FillsClipBounds(placement, bounds, 1e-4);
}

// The faces of an assembly in one configuration, for a view whose cached edges
// do not name the components. Returns nothing if the cache has several
// different states of the assembly in this configuration.
std::vector<FaceTessellation>
FacesOfConfiguration(std::span<const FaceTessellation> faces,
                     std::span<const DrawingComponent> components,
                     std::string_view document,
                     std::string_view configuration) {
  if (document.empty() || configuration.empty())
    return {};
  const auto same_place = [](const DrawingComponent *a,
                             const DrawingComponent *b) {
    return a->name == b->name && a->configuration == b->configuration &&
           a->rotation == b->rotation && a->scale == b->scale &&
           a->translation.x == b->translation.x &&
           a->translation.y == b->translation.y &&
           a->translation.z == b->translation.z;
  };
  std::vector<const DrawingComponent *> found;
  for (const AssemblyState &state : GroupComponents(components)) {
    if (state.name != document ||
        state.components.front()->top_configuration != configuration)
      continue;
    if (found.empty())
      found = state.components;
    else if (!std::equal(found.begin(), found.end(), state.components.begin(),
                         state.components.end(), same_place))
      return {};
  }
  std::map<uint64_t, std::vector<const FaceTessellation *>> groups;
  for (const FaceTessellation &face : faces)
    groups[face.source_group_offset].push_back(&face);
  // Later components of the same model refer to the faces of the first one.
  std::map<std::pair<std::string_view, std::string_view>, uint64_t> meshes;
  for (const DrawingComponent &component : components) {
    if (groups.contains(component.source_group_offset))
      meshes[{component.referenced_document, component.configuration}] =
          component.source_group_offset;
  }
  std::vector<FaceTessellation> placed;
  for (const DrawingComponent *component : found) {
    const auto mesh =
        meshes.find({component->referenced_document, component->configuration});
    if (mesh == meshes.end())
      continue;
    for (const FaceTessellation *face : groups[mesh->second])
      placed.push_back(Placed(*face, *component));
  }
  return placed;
}

// A view that shows hidden edges only lacks edges below other lines. The cache
// can lack the other line though, for example the near half of the rim of a
// cross hole. Adds the suppressed edges that no line covers to the edges.
void RestoreUncoveredEdges(const DrawingViewPlacement &placement,
                           CachedDrawingView &view) {
  // Much less than the width of a line.
  constexpr double kToleranceM = 1e-4;
  const auto project = [&](Vec3 point) {
    return Vec2{placement.scale * ColumnDot(placement.model_to_view, 0u, point),
                placement.scale *
                    ColumnDot(placement.model_to_view, 1u, point)};
  };
  const auto covers = [&](const Line3D &line, Vec2 point) {
    const Vec2 start = project(line.start);
    const Vec2 end = project(line.end);
    const Vec2 along{end.x - start.x, end.y - start.y};
    const double square = along.x * along.x + along.y * along.y;
    const double fraction = square > 0.0
                                ? std::clamp(((point.x - start.x) * along.x +
                                              (point.y - start.y) * along.y) /
                                                 square,
                                             0.0, 1.0)
                                : 0.0;
    return std::hypot(start.x + fraction * along.x - point.x,
                      start.y + fraction * along.y - point.y) <= kToleranceM;
  };
  const std::vector<Line3D> suppressed = std::move(view.suppressed_lines);
  view.suppressed_lines.clear();
  const std::vector<Line3D> drawn = view.source_lines;
  const auto is_covered = [&](const Line3D &edge) {
    const Vec2 start = project(edge.start);
    const Vec2 end = project(edge.end);
    const Vec2 middle{(start.x + end.x) / 2.0, (start.y + end.y) / 2.0};
    const auto covers_middle = [&](const Line3D &line) {
      return covers(line, middle);
    };
    return std::any_of(drawn.begin(), drawn.end(), covers_middle) ||
           std::any_of(view.break_out_lines.begin(), view.break_out_lines.end(),
                       covers_middle);
  };
  // The segments of an edge are consecutive.
  for (auto begin = suppressed.begin(); begin != suppressed.end();) {
    const auto end =
        std::find_if(begin, suppressed.end(), [&](const Line3D &line) {
          return line.source_offset != begin->source_offset;
        });
    if (!std::all_of(begin, end, is_covered))
      view.source_lines.insert(view.source_lines.end(), begin, end);
    begin = end;
  }
}

// Whether no line through the point has all others on one side.
bool IsWithinHull(std::span<const Vec2> points, Vec2 point) {
  std::vector<double> angles;
  for (const Vec2 &other : points)
    angles.push_back(std::atan2(other.y - point.y, other.x - point.x));
  if (angles.size() < 3u)
    return false;
  std::sort(angles.begin(), angles.end());
  double gap = angles.front() + 2.0 * std::numbers::pi - angles.back();
  for (std::size_t index = 1u; index < angles.size(); ++index)
    gap = std::max(gap, angles[index] - angles[index - 1u]);
  return gap <= std::numbers::pi;
}

// The complete models that fill the clip rectangle of the view, each one once.
std::vector<std::vector<FaceTessellation>>
ModelsFillingView(const DrawingViewPlacement &placement,
                  std::span<const FaceTessellation> faces,
                  std::span<const DrawingComponent> components,
                  std::string_view document) {
  // The mesh is coarser than the exact edges that define the rectangle.
  constexpr double kToleranceM = 5e-4;
  std::vector<std::vector<FaceTessellation>> models;
  std::map<uint64_t, std::vector<const FaceTessellation *>> groups;
  for (const FaceTessellation &face : faces)
    groups[face.source_group_offset].push_back(&face);
  // Meshes of components are only placed by their assembly.
  std::set<uint64_t> component_groups;
  for (const DrawingComponent &component : components)
    component_groups.insert(component.source_group_offset);
  for (const auto &[offset, group] : groups) {
    if (component_groups.contains(offset))
      continue;
    const std::string_view name = group.front()->referenced_document;
    if (!name.empty() && !document.empty() && name != document)
      continue;
    auto &model = models.emplace_back();
    for (const FaceTessellation *face : group)
      model.push_back(*face);
  }
  if (!components.empty()) {
    std::map<std::pair<std::string_view, std::string_view>, uint64_t> meshes;
    for (const DrawingComponent &component : components) {
      if (groups.contains(component.source_group_offset))
        meshes[{component.referenced_document, component.configuration}] =
            component.source_group_offset;
    }
    for (const AssemblyState &state : GroupComponents(components)) {
      auto &model = models.emplace_back();
      for (const DrawingComponent *component : state.components) {
        const auto mesh = meshes.find(
            {component->referenced_document, component->configuration});
        if (mesh == meshes.end())
          continue;
        for (const FaceTessellation *face : groups[mesh->second])
          model.push_back(Placed(*face, *component));
      }
    }
  }
  std::vector<std::vector<FaceTessellation>> found;
  for (std::vector<FaceTessellation> &model : models) {
    Bounds3 bounds;
    for (const FaceTessellation &face : model) {
      for (const Vec3 &vertex : face.vertices)
        ExtendBounds(bounds, vertex);
    }
    if (!FillsClipBounds(placement, bounds, kToleranceM))
      continue;
    // The same model can be stored again for another view.
    const auto is_same = [&](const std::vector<FaceTessellation> &other) {
      return std::equal(
          other.begin(), other.end(), model.begin(), model.end(),
          [](const FaceTessellation &a, const FaceTessellation &b) {
            return std::equal(a.vertices.begin(), a.vertices.end(),
                              b.vertices.begin(), b.vertices.end(),
                              [](const Vec3 &p, const Vec3 &q) {
                                return p.x == q.x && p.y == q.y && p.z == q.z;
                              });
          });
    };
    if (std::none_of(found.begin(), found.end(), is_same))
      found.push_back(std::move(model));
  }
  return found;
}

// The faces of a shaded view whose cached edges are missing or do not tell the
// faces. Returns nothing if no model fills the view, or if several different
// ones do.
std::vector<FaceTessellation>
FacesFillingView(const DrawingViewPlacement &placement,
                 std::span<const FaceTessellation> faces,
                 std::span<const DrawingComponent> components,
                 std::string_view document) {
  auto models = ModelsFillingView(placement, faces, components, document);
  if (models.size() != 1u)
    return {};
  return std::move(models.front());
}

// A view and its alternate position have the same direction, scale and often
// the same bounds. Their buckets have the order of the views, and the bucket of
// a view precedes those of its alternate positions. Views can lack a bucket.
template <typename Unresolved>
std::vector<std::pair<std::size_t, std::size_t>>
MatchAlternatePositions(const std::vector<CachedDrawingView> &buckets,
                        const std::vector<DrawingViewPlacement> &placements,
                        const Unresolved &unresolved) {
  std::vector<std::size_t> views;
  bool has_alternate_position = false;
  for (std::size_t i = 0u; i < placements.size(); ++i) {
    const std::size_t first_alternate = i;
    while (i + 1u < placements.size() && placements[i].alternate_position)
      ++i;
    has_alternate_position |= i != first_alternate;
    views.push_back(i);
    for (std::size_t j = first_alternate; j < i; ++j)
      views.push_back(j);
  }
  std::vector<std::size_t> open;
  for (std::size_t i = 0u; i < buckets.size(); ++i) {
    if (unresolved(buckets[i]))
      open.push_back(i);
  }
  if (!has_alternate_position || open.size() != buckets.size() ||
      open.size() > views.size())
    return {};
  const auto fits = [&](std::size_t bucket, std::size_t view) {
    return MatchesViewSignature(placements[views[view]], buckets[bucket]);
  };
  // The first and the last view that each bucket can have in this order.
  std::vector<std::size_t> first(open.size()), last(open.size());
  std::size_t view = 0u;
  for (std::size_t i = 0u; i < open.size(); ++i, ++view) {
    while (view < views.size() && !fits(i, view))
      ++view;
    if (view >= views.size())
      return {};
    first[i] = view;
  }
  view = views.size();
  for (std::size_t i = open.size(); i-- > 0u;) {
    do {
      if (view == 0u)
        return {};
      --view;
    } while (!fits(i, view));
    last[i] = view;
  }
  std::vector<std::pair<std::size_t, std::size_t>> matches;
  for (std::size_t i = 0u; i < open.size(); ++i) {
    std::optional<std::size_t> found;
    if (first[i] == last[i]) {
      found = first[i];
    } else {
      std::size_t count = 0u;
      for (std::size_t j = first[i]; j <= last[i]; ++j) {
        if (fits(i, j) && FillsClipBounds(placements[views[j]], buckets[i])) {
          found = j;
          ++count;
        }
      }
      if (count != 1u)
        found.reset();
    }
    if (found)
      matches.emplace_back(i, views[*found]);
  }
  return matches;
}

bool IsFlat(const CachedDrawingView &bucket) {
  constexpr double kTolerance = 1e-9;
  return !bucket.source_lines.empty() &&
         std::abs(bucket.direction.z - 1.0) < kTolerance &&
         std::all_of(bucket.source_lines.begin(), bucket.source_lines.end(),
                     [](const Line3D &line) {
                       return std::abs(line.start.z) < kTolerance &&
                              std::abs(line.end.z) < kTolerance;
                     });
}

// How edges in the plane of the sheet lie in the clip rectangle of a view.
struct SheetFit {
  // Sides that end at the clip rectangle, as those of a broken view do.
  int cut_sides = 0;
  // Sides at the distance that SolidWorks leaves around a detail view.
  int detail_sides = 0;
  // Whether two opposite sides end at the clip rectangle.
  bool spans = false;
};

std::optional<SheetFit> FitOnSheet(const DrawingViewPlacement &placement,
                                   const CachedDrawingView &bucket) {
  // The clip rectangle of a detail view is 1.2 times as large as the detail.
  constexpr double kDetailMargin = 1.0 / 12.0;
  constexpr double kDetailTolerance = 0.004;
  constexpr double kCutTolerance = 0.002;
  if (!IsFlat(bucket) ||
      std::abs(placement.scale * bucket.scale_denominator - 1.0) >= 1e-7)
    return std::nullopt;
  const Vec3 first = bucket.source_lines.front().start;
  Rect2 bounds{{first.x, first.y}, {first.x, first.y}};
  for (const Line3D &line : bucket.source_lines) {
    for (const Vec3 &point : {line.start, line.end}) {
      bounds.min = {std::min(bounds.min.x, point.x),
                    std::min(bounds.min.y, point.y)};
      bounds.max = {std::max(bounds.max.x, point.x),
                    std::max(bounds.max.y, point.y)};
    }
  }
  const Rect2 &clip = placement.clip_bounds;
  const double width = clip.max.x - clip.min.x;
  const double height = clip.max.y - clip.min.y;
  if (width <= 0.0 || height <= 0.0)
    return std::nullopt;
  const std::array<double, 4> margins = {
      (placement.center.x + bounds.min.x - clip.min.x) / width,
      (clip.max.x - placement.center.x - bounds.max.x) / width,
      (placement.center.y + bounds.min.y - clip.min.y) / height,
      (clip.max.y - placement.center.y - bounds.max.y) / height};
  const double smallest = *std::min_element(margins.begin(), margins.end());
  if (smallest < -kCutTolerance)
    return std::nullopt;
  SheetFit fit;
  for (const double margin : margins) {
    if (std::abs(margin) < kCutTolerance)
      ++fit.cut_sides;
    if (smallest > kDetailMargin - kDetailTolerance &&
        std::abs(margin - kDetailMargin) < kDetailTolerance)
      ++fit.detail_sides;
  }
  fit.spans = (std::abs(margins[0]) < kCutTolerance &&
               std::abs(margins[1]) < kCutTolerance) ||
              (std::abs(margins[2]) < kCutTolerance &&
               std::abs(margins[3]) < kCutTolerance);
  return fit;
}

// Finds the views whose edges are in the plane of the sheet. The bucket of a
// detail view often has the name of another view or none, and a broken view has
// one bucket for each of its parts.
void ResolveSheetBuckets(std::vector<CachedDrawingView> &buckets,
                         const std::vector<DrawingViewPlacement> &placements) {
  struct Match {
    std::size_t bucket = 0u;
    std::size_t placement = 0u;
    bool named = false;
    bool part = false;
  };
  std::vector<Match> matches;
  for (std::size_t i = 0u; i < buckets.size(); ++i) {
    std::vector<Match> candidates;
    for (std::size_t j = 0u; j < placements.size(); ++j) {
      const DrawingViewPlacement &placement = placements[j];
      const auto fit = FitOnSheet(placement, buckets[i]);
      if (!fit)
        continue;
      if (placement.name == buckets[i].name) {
        // The edges of a flat model can be in one plane as well.
        const bool scaled = std::abs(placement.scale - 1.0) > 1e-7;
        if (!MatchesViewSignature(placement, buckets[i]) ||
            (scaled && fit->cut_sides + fit->detail_sides > 0)) {
          candidates = {{i, j, true, fit->detail_sides == 0}};
          break;
        }
        continue;
      }
      const bool has_bucket = std::any_of(
          buckets.begin(), buckets.end(), [&](const CachedDrawingView &item) {
            return item.name == placement.name;
          });
      if (fit->cut_sides >= 3 || fit->detail_sides >= 2 ||
          (fit->detail_sides == 1 && placement.renamed && !has_bucket))
        candidates.push_back({i, j, false, fit->detail_sides == 0});
    }
    if (candidates.size() == 1u)
      matches.push_back(candidates.front());
  }

  // The parts of a broken view follow each other. Together they reach two
  // opposite sides of the clip rectangle, which no other view can contain.
  const auto is_matched = [&](std::size_t i) {
    return std::any_of(matches.begin(), matches.end(),
                       [&](const Match &match) { return match.bucket == i; });
  };
  const auto has_placement_name = [&](std::size_t i) {
    return std::any_of(placements.begin(), placements.end(),
                       [&](const DrawingViewPlacement &placement) {
                         return placement.name == buckets[i].name;
                       });
  };
  for (std::size_t begin = 0u; begin < buckets.size(); ++begin) {
    std::size_t end = begin;
    CachedDrawingView joined;
    while (end < buckets.size() && IsFlat(buckets[end]) && !is_matched(end) &&
           !has_placement_name(end) &&
           buckets[end].scale_denominator == buckets[begin].scale_denominator) {
      joined.source_lines.insert(joined.source_lines.end(),
                                 buckets[end].source_lines.begin(),
                                 buckets[end].source_lines.end());
      ++end;
    }
    if (end < begin + 2u)
      continue;
    joined.direction = buckets[begin].direction;
    joined.scale_denominator = buckets[begin].scale_denominator;
    std::vector<std::size_t> views;
    for (std::size_t j = 0u; j < placements.size(); ++j) {
      const auto fit = FitOnSheet(placements[j], joined);
      if (fit && fit->spans)
        views.push_back(j);
    }
    if (views.size() == 1u &&
        std::none_of(matches.begin(), matches.end(), [&](const Match &match) {
          return match.placement == views.front();
        })) {
      for (std::size_t i = begin; i < end; ++i)
        matches.push_back({i, views.front(), false, true});
    }
    begin = end - 1u;
  }

  std::vector<bool> merged(buckets.size(), false);
  for (std::size_t j = 0u; j < placements.size(); ++j) {
    const DrawingViewPlacement &placement = placements[j];
    std::vector<Match> own;
    for (const Match &match : matches) {
      if (match.placement == j)
        own.push_back(match);
    }
    if (std::any_of(own.begin(), own.end(),
                    [](const Match &match) { return match.named; }))
      std::erase_if(own, [](const Match &match) { return !match.named; });
    if (own.empty() ||
        (own.size() > 1u &&
         std::any_of(own.begin(), own.end(),
                     [](const Match &match) { return !match.part; })))
      continue;
    const auto is_own = [&](std::size_t i) {
      return std::any_of(own.begin(), own.end(), [&](const Match &match) {
        return match.bucket == i;
      });
    };
    // Another bucket of this name belongs to the view only if it fits.
    std::vector<std::size_t> others;
    bool ambiguous = false;
    for (std::size_t i = 0u; i < buckets.size(); ++i) {
      if (merged[i] || is_own(i) || buckets[i].name != placement.name)
        continue;
      others.push_back(i);
      ambiguous |= MatchesScaleAndDirection(placement, buckets[i]);
    }
    if (ambiguous)
      continue;
    for (const std::size_t i : others)
      buckets[i].name = "view@" + std::to_string(buckets[i].source_offset);
    CachedDrawingView &target = buckets[own.front().bucket];
    target.name = placement.name;
    target.geometry.name = placement.name;
    target.on_sheet = true;
    for (std::size_t k = 1u; k < own.size(); ++k) {
      const auto &lines = buckets[own[k].bucket].source_lines;
      target.source_lines.insert(target.source_lines.end(), lines.begin(),
                                 lines.end());
      merged[own[k].bucket] = true;
    }
  }
  std::size_t index = 0u;
  std::erase_if(buckets, [&](const CachedDrawingView &) {
    return static_cast<bool>(merged[index++]);
  });
}

// The bucket of a detail view has the name of the view that it enlarges. Gives
// it the name of the detail view, which is a renamed view.
void ResolveDetailBuckets(
    std::vector<CachedDrawingView> &buckets,
    const std::vector<DrawingViewPlacement> &placements) {
  const auto has_name = [&](const std::string &name) {
    return std::any_of(
        buckets.begin(), buckets.end(),
        [&](const CachedDrawingView &item) { return item.name == name; });
  };
  std::vector<std::pair<std::size_t, std::size_t>> matches;
  for (std::size_t i = 0u; i < buckets.size(); ++i) {
    const auto owner = std::find_if(placements.begin(), placements.end(),
                                    [&](const DrawingViewPlacement &item) {
                                      return item.name == buckets[i].name;
                                    });
    if (owner == placements.end() || buckets[i].source_lines.empty() ||
        IsFlat(buckets[i]) ||
        MatchesScaleAndDirection(*owner, buckets[i]) ||
        std::none_of(buckets.begin(), buckets.end(),
                     [&](const CachedDrawingView &other) {
                       return &other != &buckets[i] &&
                              other.name == buckets[i].name &&
                              MatchesScaleAndDirection(*owner, other);
                     }))
      continue;
    std::optional<std::size_t> match;
    std::size_t count = 0u;
    for (std::size_t j = 0u; j < placements.size(); ++j) {
      if (placements[j].renamed && !has_name(placements[j].name) &&
          MatchesScaleAndDirection(placements[j], buckets[i])) {
        match = j;
        ++count;
      }
    }
    if (count == 1u)
      matches.emplace_back(i, *match);
  }
  for (const auto &[i, j] : matches) {
    if (std::count_if(matches.begin(), matches.end(), [&](const auto &other) {
          return other.second == j;
        }) != 1)
      continue;
    buckets[i].name = placements[j].name;
    buckets[i].geometry.name = placements[j].name;
  }
}

struct ViewMatch {
  std::size_t bucket = 0u;
  std::size_t view = 0u;
  bool by_order = false;
};

// Finds the views of the buckets without a view name from the scale, the
// direction and the bounds. `free_views` are those without a bucket.
std::vector<ViewMatch>
MatchViewSignatures(const std::vector<CachedDrawingView> &buckets,
                    const std::vector<DrawingViewPlacement> &placements,
                    const std::vector<std::size_t> &open_buckets,
                    const std::vector<std::size_t> &free_views) {
  std::map<std::size_t, std::set<std::size_t>> candidates;
  std::set<std::pair<std::size_t, std::size_t>> filled;
  for (const std::size_t i : open_buckets) {
    for (const std::size_t j : free_views) {
      if (!MatchesViewSignature(placements[j], buckets[i]))
        continue;
      candidates[i].insert(j);
      if (FillsClipBounds(placements[j], buckets[i]))
        filled.emplace(i, j);
    }
  }
  // A view and its alternate position can hardly be told apart.
  const auto has_alternate = [&](std::size_t view) {
    return placements[view].alternate_position ||
           (view > 0u && placements[view - 1u].alternate_position);
  };
  const auto count_buckets = [&](const auto &predicate) {
    return std::count_if(candidates.begin(), candidates.end(), predicate);
  };

  std::vector<ViewMatch> matches;
  const auto take = [&](std::size_t bucket, std::size_t view, bool by_order) {
    matches.push_back({bucket, view, by_order});
    candidates.erase(bucket);
    for (auto &[other, views] : candidates)
      views.erase(view);
  };
  // The only view that fits, if no other bucket depends on it as well.
  const auto match_single = [&] {
    for (const auto &[bucket, views] : candidates) {
      if (views.size() != 1u)
        continue;
      const std::size_t view = *views.begin();
      const bool strict = has_alternate(view);
      if (count_buckets([&](const auto &other) {
            return strict ? other.second.contains(view) : other.second == views;
          }) != 1)
        continue;
      take(bucket, view, false);
      return true;
    }
    return false;
  };
  // The only view that the bucket fills, if no other bucket fills it as well.
  const auto match_filled = [&] {
    for (const auto &[bucket, views] : candidates) {
      std::vector<std::size_t> found;
      for (const std::size_t view : views) {
        if (filled.contains({bucket, view}))
          found.push_back(view);
      }
      if (found.size() != 1u || has_alternate(found.front()) ||
          count_buckets([&](const auto &other) {
            return other.second.contains(found.front()) &&
                   filled.contains({other.first, found.front()});
          }) != 1)
        continue;
      take(bucket, found.front(), false);
      return true;
    }
    return false;
  };
  // The buckets of views that do not depend on another view have the order of
  // the views. Sections, details and alternate positions follow their parent.
  const auto match_order = [&] {
    for (const auto &[bucket, views] : candidates) {
      if (views.size() < 2u ||
          std::any_of(views.begin(), views.end(), [&](std::size_t view) {
            return has_alternate(view) || placements[view].renamed ||
                   placements[view].name.find("SectionAssembly") !=
                       std::string::npos;
          }))
        continue;
      const auto fills = [&](std::size_t item) {
        std::vector<bool> result;
        for (const std::size_t view : views)
          result.push_back(filled.contains({item, view}));
        return result;
      };
      std::vector<std::size_t> group;
      bool separate = true;
      for (const auto &[other, other_views] : candidates) {
        if (other_views == views && fills(other) == fills(bucket))
          group.push_back(other);
        else
          separate &= std::none_of(
              other_views.begin(), other_views.end(),
              [&](std::size_t view) { return views.contains(view); });
      }
      if (!separate || group.size() != views.size())
        continue;
      const std::vector<std::size_t> ordered(views.begin(), views.end());
      for (std::size_t k = 0u; k < group.size(); ++k)
        take(group[k], ordered[k], true);
      return true;
    }
    return false;
  };
  while (match_single() || match_filled() || match_order()) {
  }

  // Shaded detail views without active edges store all edges of the model, not
  // only those in the detail. They remain, and belong together if scale and
  // direction leave no other choice. Buckets with active edges can also belong
  // to a broken view, whose parts are not placed yet.
  const auto is_open = [&](std::size_t bucket, std::size_t view) {
    return std::none_of(matches.begin(), matches.end(),
                        [&](const ViewMatch &match) {
                          return match.bucket == bucket || match.view == view;
                        }) &&
           !has_alternate(view) && buckets[bucket].only_suppressed_edges &&
           MatchesScaleAndDirection(placements[view], buckets[bucket]);
  };
  std::vector<ViewMatch> partial;
  for (const std::size_t i : open_buckets) {
    for (const std::size_t j : free_views) {
      if (is_open(i, j) &&
          std::count_if(free_views.begin(), free_views.end(),
                        [&](std::size_t view) { return is_open(i, view); }) ==
              1 &&
          std::count_if(
              open_buckets.begin(), open_buckets.end(),
              [&](std::size_t bucket) { return is_open(bucket, j); }) == 1)
        partial.push_back({i, j, false});
    }
  }
  matches.insert(matches.end(), partial.begin(), partial.end());
  return matches;
}

// The buckets have the order of the views, apart from those of alternate
// positions and of some broken views. If the known pairs confirm it, a bucket
// between two of them belongs to a view between them. A view can have further
// buckets, so a pair counts only if the order leaves no other choice.
std::vector<ViewMatch>
MatchBetweenKnownViews(const std::vector<CachedDrawingView> &buckets,
                       const std::vector<DrawingViewPlacement> &placements,
                       const std::vector<std::optional<std::size_t>> &owners) {
  std::vector<std::size_t> views(placements.size());
  std::iota(views.begin(), views.end(), std::size_t{0u});
  std::sort(views.begin(), views.end(), [&](std::size_t a, std::size_t b) {
    return placements[a].name_offset < placements[b].name_offset;
  });
  std::vector<std::pair<std::size_t, std::size_t>> known;
  for (std::size_t i = 0u; i < buckets.size(); ++i) {
    if (!owners[i])
      continue;
    const auto position = static_cast<std::size_t>(
        std::find(views.begin(), views.end(), *owners[i]) - views.begin());
    if (!known.empty() && known.back().second >= position)
      return {};
    known.emplace_back(i, position);
  }
  if (known.empty() || std::any_of(placements.begin(), placements.end(),
                                   [](const DrawingViewPlacement &view) {
                                     return view.alternate_position;
                                   }))
    return {};
  known.emplace_back(buckets.size(), placements.size());

  std::vector<ViewMatch> matches;
  std::size_t first_bucket = 0u, first_view = 0u;
  for (const auto &[end_bucket, end_view] : known) {
    const std::size_t view_count = end_view - first_view;
    const auto fits = [&](std::size_t bucket, std::size_t view) {
      return !buckets[bucket].source_lines.empty() &&
             MatchesViewSignature(placements[views[view]], buckets[bucket]);
    };
    // The earliest and the latest bucket that each view can have.
    std::vector<std::size_t> earliest, latest;
    std::size_t bucket = first_bucket;
    for (std::size_t view = first_view; view < end_view; ++view) {
      while (bucket < end_bucket && !fits(bucket, view))
        ++bucket;
      if (bucket == end_bucket)
        break;
      earliest.push_back(bucket++);
    }
    if (view_count > 0u && earliest.size() == view_count) {
      bucket = end_bucket;
      for (std::size_t view = end_view; view-- > first_view;) {
        while (!fits(--bucket, view)) {
        }
        latest.insert(latest.begin(), bucket);
      }
      for (std::size_t k = 0u; k < view_count; ++k) {
        if (earliest[k] == latest[k])
          matches.push_back({earliest[k], views[first_view + k], true});
      }
    }
    // The buckets of some cropped views have the default direction instead of
    // that of the view, and all edges of the model.
    if (view_count == 1u && end_bucket == first_bucket + 1u &&
        earliest.empty()) {
      const CachedDrawingView &only = buckets[first_bucket];
      const DrawingViewPlacement &view = placements[views[first_view]];
      if (!only.source_lines.empty() && !IsFlat(only) &&
          only.direction.z == 1.0 &&
          std::abs(view.scale * only.scale_denominator - 1.0) < 1e-7 &&
          !MatchesScaleAndDirection(view, only))
        matches.push_back({first_bucket, views[first_view], true});
    }
    first_bucket = end_bucket + 1u;
    first_view = end_view + 1u;
  }
  return matches;
}

// Returns the names of the views that were assigned only by their order.
std::vector<std::string>
ResolveViewBuckets(std::vector<CachedDrawingView> &buckets,
                   const std::vector<DrawingViewPlacement> &placements,
                   const KeywordViews &keywords) {
  ResolveSheetBuckets(buckets, placements);
  ResolveDetailBuckets(buckets, placements);
  const auto unresolved = [&](const CachedDrawingView &bucket) {
    // Some caches reference a component or model rather than a drawing view.
    // Only a name present in the placement table establishes ownership.
    return std::none_of(placements.begin(), placements.end(),
                        [&](const DrawingViewPlacement &placement) {
                          return placement.name == bucket.name;
                        });
  };
  std::vector<std::size_t> open_buckets, free_views;
  std::set<std::string> claimed;
  for (std::size_t i = 0u; i < buckets.size(); ++i) {
    if (unresolved(buckets[i]))
      open_buckets.push_back(i);
    else
      claimed.insert(buckets[i].name);
  }
  for (std::size_t j = 0u; j < placements.size(); ++j) {
    if (!claimed.contains(placements[j].name))
      free_views.push_back(j);
  }
  std::vector<ViewMatch> matches =
      MatchViewSignatures(buckets, placements, open_buckets, free_views);
  const auto alternates =
      MatchAlternatePositions(buckets, placements, unresolved);
  const auto agrees = [&](const std::pair<std::size_t, std::size_t> &item) {
    return std::all_of(
        matches.begin(), matches.end(), [&](const ViewMatch &match) {
          return (match.bucket == item.first) == (match.view == item.second);
        });
  };
  if (std::all_of(alternates.begin(), alternates.end(), agrees)) {
    for (const auto &[i, j] : alternates) {
      if (std::none_of(
              matches.begin(), matches.end(),
              [i = i](const ViewMatch &match) { return match.bucket == i; }))
        matches.push_back({i, j, false});
    }
  }
  std::vector<std::optional<std::size_t>> owners(buckets.size());
  for (std::size_t i = 0u; i < buckets.size(); ++i) {
    for (std::size_t j = 0u; j < placements.size(); ++j) {
      if (placements[j].name == buckets[i].name)
        owners[i] = j;
    }
  }
  for (const ViewMatch &match : matches)
    owners[match.bucket] = match.view;
  const auto between = MatchBetweenKnownViews(buckets, placements, owners);
  matches.insert(matches.end(), between.begin(), between.end());
  std::vector<std::string> by_order;
  for (const ViewMatch &match : matches) {
    CachedDrawingView &bucket = buckets[match.bucket];
    const std::string &name = placements[match.view].name;
    bucket.name = name;
    bucket.geometry.name = name;
    if (const auto document = keywords.documents.find(name);
        document != keywords.documents.end())
      bucket.referenced_document = document->second;
    if (match.by_order)
      by_order.push_back(name);
  }
  return by_order;
}

bool HasUsableEdges(const DrawingViewPlacement &placement,
                    const CachedDrawingView &bucket) {
  return !bucket.source_lines.empty() &&
         (!bucket.only_suppressed_edges ||
          placement.display_mode.value_or(DrawingDisplayMode::kShaded) ==
              DrawingDisplayMode::kShaded);
}

// The cache has the pieces of a broken view on the sheet, the edges of the
// whole model or both. Prefers the pieces if none is missing. Returns whether
// the view has to be broken here.
bool PrepareBrokenView(std::vector<CachedDrawingView> &buckets,
                       std::span<const DrawingViewPlacement> placements,
                       DrawingViewPlacement &placement,
                       const internal::BrokenView &broken) {
  constexpr double kToleranceM = 1e-4;
  Rect2 pieces{{1e9, 1e9}, {-1e9, -1e9}};
  bool has_edges = false;
  for (const CachedDrawingView &bucket : buckets) {
    if (bucket.name != placement.name || !HasUsableEdges(placement, bucket))
      continue;
    has_edges = true;
    if (!bucket.on_sheet)
      continue;
    for (const Line3D &line : bucket.source_lines) {
      for (const Vec3 &point : {line.start, line.end}) {
        pieces.min.x = std::min(pieces.min.x, point.x + placement.center.x);
        pieces.min.y = std::min(pieces.min.y, point.y + placement.center.y);
        pieces.max.x = std::max(pieces.max.x, point.x + placement.center.x);
        pieces.max.y = std::max(pieces.max.y, point.y + placement.center.y);
      }
    }
  }
  const Rect2 &clip = placement.clip_bounds;
  if (pieces.min.x < clip.min.x + kToleranceM &&
      pieces.min.y < clip.min.y + kToleranceM &&
      pieces.max.x > clip.max.x - kToleranceM &&
      pieces.max.y > clip.max.y - kToleranceM)
    return false;

  DrawingViewPlacement whole = placement;
  whole.clip_bounds = whole.outer_bounds = broken.whole;
  CachedDrawingView *model = nullptr;
  std::size_t models = 0u;
  for (CachedDrawingView &bucket : buckets) {
    const bool belongs_to_other = std::any_of(
        placements.begin(), placements.end(),
        [&](const DrawingViewPlacement &other) {
          return other.name == bucket.name && other.name != placement.name;
        });
    if (belongs_to_other || bucket.on_sheet || IsFlat(bucket) ||
        !HasUsableEdges(placement, bucket) ||
        !MatchesScaleAndDirection(whole, bucket) ||
        !FillsClipBounds(whole, bucket))
      continue;
    model = &bucket;
    ++models;
  }
  if (models != 1u && has_edges)
    return false;
  for (CachedDrawingView &bucket : buckets) {
    if (bucket.name == placement.name && &bucket != model)
      bucket.name = "view@" + std::to_string(bucket.source_offset);
  }
  if (models == 1u) {
    model->name = placement.name;
    model->geometry.name = placement.name;
  }
  placement = std::move(whole);
  return true;
}

std::pair<double, double>
FindStandardSheetSize(std::span<const uint8_t> definition,
                      std::span<const std::string> sheet_names,
                      std::string_view sheet_name) {
  static constexpr std::array<std::pair<double, double>, 5> kLandscapeSizes = {
      {{1.189, 0.841},
       {0.841, 0.594},
       {0.594, 0.420},
       {0.420, 0.297},
       {0.297, 0.210}}};
  if (definition.size() < 16u)
    return {0.0, 0.0};
  const auto range = FindDrawingSheetRange(definition, sheet_names, sheet_name);
  const std::size_t range_begin = range ? range->first : 0u;
  const std::size_t range_end = range ? range->second : definition.size();
  // The sheet record stores the scale as two numbers, two bytes, the height, the
  // width and a byte 1. The last record belongs to the sheet itself, an earlier
  // one to its default format.
  constexpr std::size_t kScaleBytes = 18u;
  std::optional<std::pair<double, double>> stored;
  std::vector<std::pair<double, double>> candidates;
  for (std::size_t offset = range_begin; offset + 16u <= range_end; ++offset) {
    const double first = ReadF64Le(definition, offset);
    const double second = ReadF64Le(definition, offset + 8u);
    if (!std::isfinite(first) || !std::isfinite(second))
      continue;
    for (const auto& [width, height] : kLandscapeSizes) {
      if ((std::abs(first - width) < 1e-9 &&
           std::abs(second - height) < 1e-9) ||
          (std::abs(first - height) < 1e-9 &&
           std::abs(second - width) < 1e-9)) {
        if (offset >= range_begin + kScaleBytes && offset + 17u <= range_end &&
            definition[offset + 16u] == 1u) {
          const double numerator = ReadF64Le(definition, offset - kScaleBytes);
          const double denominator =
              ReadF64Le(definition, offset - kScaleBytes + 8u);
          if (numerator >= 1e-3 && numerator <= 1e4 && denominator >= 1e-3 &&
              denominator <= 1e4)
            stored = std::pair{second, first};
        }
        for (const auto &size :
             {std::pair{first, second}, std::pair{second, first}}) {
          if (std::find(candidates.begin(), candidates.end(), size) ==
              candidates.end())
            candidates.push_back(size);
        }
      }
    }
  }
  if (stored)
    return *stored;
  if (candidates.empty())
    return {0.0, 0.0};
  auto selected = candidates.front();
  std::size_t most_format_lines = 0u;
  for (const auto &size : candidates) {
    auto lines = DrawingGeometryReader::ReadSheetFormatLines(
        definition, sheet_names, sheet_name, size.first, size.second);
    if (lines.ok() && lines.value().size() > most_format_lines) {
      most_format_lines = lines.value().size();
      selected = size;
    }
  }
  return selected;
}

bool ReadPlacementTransform(std::span<const uint8_t> definition,
                            std::size_t placement_offset,
                            std::array<double, 9> &model_to_view,
                            Vec3 &translation, double &scale) {
  if (placement_offset >= kMatrixBeforePlacement) {
    const std::size_t matrix_offset = placement_offset - kMatrixBeforePlacement;
    std::array<double, 9> candidate{};
    for (std::size_t index = 0; index < candidate.size(); ++index) {
      candidate[index] = ReadF64Le(definition, matrix_offset + index * 8u);
    }
    const double candidate_scale = ReadF64Le(definition, matrix_offset + 96u);
    if (ValidMatrix(candidate) && std::isfinite(candidate_scale) &&
        candidate_scale > 0.0 && candidate_scale <= 1000.0) {
      model_to_view = candidate;
      translation = {ReadF64Le(definition, matrix_offset + 72u),
                     ReadF64Le(definition, matrix_offset + 80u),
                     ReadF64Le(definition, matrix_offset + 88u)};
      scale = candidate_scale;
      return true;
    }
  }

  // SolidWorks serializes three consecutive transforms before the placement
  // bounds. The bytes before them depend on the release. Each transform starts
  // with a flag byte: 0x00 omits the 72-byte 3x3 rotation matrix (identity),
  // 0x01 stores all 9 doubles, followed by 3 translation doubles, 1 scale
  // double, and a trailing 0x00 byte.
  constexpr double kMinimumScale = 1e-4;
  constexpr double kMaximumScale = 1e4;
  for (std::size_t rotated_count = 0u; rotated_count <= 3u; ++rotated_count) {
    const std::size_t block_bytes = 102u + rotated_count * 72u;
    if (placement_offset < block_bytes)
      continue;
    std::size_t pos = placement_offset - block_bytes;
    std::array<double, 9> first_matrix = {1.0, 0.0, 0.0, 0.0, 1.0,
                                          0.0, 0.0, 0.0, 1.0};
    Vec3 first_translation{};
    double first_scale = 0.0;
    bool ok = true;
    for (int t = 0; t < 3; ++t) {
      if (pos >= placement_offset) {
        ok = false;
        break;
      }
      const uint8_t has_rotation = definition[pos++];
      if (has_rotation != 0u && has_rotation != 1u) {
        ok = false;
        break;
      }
      std::array<double, 9> mat = {1.0, 0.0, 0.0, 0.0, 1.0,
                                   0.0, 0.0, 0.0, 1.0};
      if (has_rotation == 1u) {
        if (pos + 72u > placement_offset) {
          ok = false;
          break;
        }
        for (std::size_t index = 0; index < mat.size(); ++index) {
          mat[index] = ReadF64Le(definition, pos + index * 8u);
        }
        if (!ValidMatrix(mat)) {
          ok = false;
          break;
        }
        pos += 72u;
      }
      if (pos + 33u > placement_offset) {
        ok = false;
        break;
      }
      const Vec3 tr{ReadF64Le(definition, pos),
                    ReadF64Le(definition, pos + 8u),
                    ReadF64Le(definition, pos + 16u)};
      const double sc = ReadF64Le(definition, pos + 24u);
      if (!std::isfinite(tr.x) || !std::isfinite(tr.y) ||
          !std::isfinite(tr.z) || !std::isfinite(sc) || sc < kMinimumScale ||
          sc > kMaximumScale || definition[pos + 32u] != 0u) {
        ok = false;
        break;
      }
      if (t == 0) {
        first_matrix = mat;
        first_translation = tr;
        first_scale = sc;
      }
      pos += 33u;
    }
    if (ok && pos == placement_offset) {
      model_to_view = first_matrix;
      translation = first_translation;
      scale = first_scale;
      return true;
    }
  }
  return false;
}

} // namespace

std::vector<std::array<Vec2, 3>>
DrawingGeometryReader::ClipTriangleToRect(const std::array<Vec2, 3> &triangle,
                                          const Rect2 &bounds) {
  if (bounds.min.x > bounds.max.x || bounds.min.y > bounds.max.y)
    return {};
  std::vector<Vec2> polygon(triangle.begin(), triangle.end());
  const auto clip_edge = [&](bool x_axis, double boundary, bool keep_less) {
    if (polygon.empty())
      return;
    std::vector<Vec2> output;
    output.reserve(polygon.size() + 1u);
    const auto coordinate = [&](const Vec2 &point) {
      return x_axis ? point.x : point.y;
    };
    const auto inside = [&](const Vec2 &point) {
      return keep_less ? coordinate(point) <= boundary
                       : coordinate(point) >= boundary;
    };
    Vec2 previous = polygon.back();
    bool previous_inside = inside(previous);
    for (const Vec2 current : polygon) {
      const bool current_inside = inside(current);
      if (current_inside != previous_inside) {
        const double previous_coordinate = coordinate(previous);
        const double difference = coordinate(current) - previous_coordinate;
        if (std::abs(difference) > 1e-15) {
          const double fraction = (boundary - previous_coordinate) / difference;
          output.push_back(
              Vec2{previous.x + (current.x - previous.x) * fraction,
                   previous.y + (current.y - previous.y) * fraction});
        }
      }
      if (current_inside)
        output.push_back(current);
      previous = current;
      previous_inside = current_inside;
    }
    polygon = std::move(output);
  };
  clip_edge(true, bounds.min.x, false);
  clip_edge(true, bounds.max.x, true);
  clip_edge(false, bounds.min.y, false);
  clip_edge(false, bounds.max.y, true);

  std::vector<std::array<Vec2, 3>> result;
  if (polygon.size() < 3u)
    return result;
  result.reserve(polygon.size() - 2u);
  for (std::size_t index = 1u; index + 1u < polygon.size(); ++index) {
    const std::array<Vec2, 3> clipped = {polygon.front(), polygon[index],
                                         polygon[index + 1u]};
    const double area =
        (clipped[1].x - clipped[0].x) * (clipped[2].y - clipped[0].y) -
        (clipped[1].y - clipped[0].y) * (clipped[2].x - clipped[0].x);
    if (std::abs(area) >= 1e-14)
      result.push_back(clipped);
  }
  return result;
}

Result<std::vector<DrawingViewPlacement>>
DrawingGeometryReader::ReadViewPlacements(
    std::span<const uint8_t> definition,
    std::span<const std::string> view_names) {
  const std::set<std::string> known_names(view_names.begin(), view_names.end());
  const std::vector<NamedOffset> names =
      FindViewObjects(definition, known_names);
  if (names.empty()) {
    return Result<std::vector<DrawingViewPlacement>>::Err(
        "No requested drawing view object names found in Definition");
  }

  // An alternate position is an object within the view that it belongs to. The
  // placement of that view follows those of its alternate positions.
  constexpr std::string_view kOverlayClass = "moOverlayView";
  const auto overlay_class =
      std::search(definition.begin(), definition.end(), kOverlayClass.begin(),
                  kOverlayClass.end());

  std::vector<DrawingViewPlacement> placements;
  std::set<std::string> seen;
  for (std::size_t offset = 112u; offset + 88u <= definition.size(); ++offset) {
    std::array<double, 11> values{};
    if (!IsPlacementRecord(definition, offset, values))
      continue;
    const auto name =
        std::upper_bound(names.begin(), names.end(), offset,
                         [](std::size_t value, const NamedOffset &item) {
                           return value < item.offset;
                         });
    if (name == names.begin())
      continue;
    auto owner_position = std::prev(name);
    std::size_t alternate_count = 0u;
    if (overlay_class != definition.end()) {
      const auto first_overlay =
          static_cast<std::size_t>(overlay_class - definition.begin());
      auto parent = owner_position;
      std::size_t count = 0u;
      while (parent != names.begin() && count < placements.size() &&
             parent->offset > first_overlay) {
        const DrawingViewPlacement &item =
            placements[placements.size() - 1u - count];
        if (item.name != parent->name || item.source_offset <= parent->offset)
          break;
        --parent;
        ++count;
      }
      if (count > 0u && !seen.contains(parent->name)) {
        alternate_count = count;
        owner_position = parent;
      }
    }
    const bool closes_parent = alternate_count > 0u;
    if (owner_position->renamed) {
      // A section view is known by the name of its section assembly, which
      // precedes it.
      auto listed = owner_position;
      while (listed != names.begin() && listed->renamed)
        --listed;
      if (IsSectionAssemblyName(listed->name) && !seen.contains(listed->name))
        owner_position = listed;
    }
    // The placement of a view follows those of the views that it contains.
    if (!closes_parent && seen.contains(owner_position->name)) {
      const auto is_placed = [&](const NamedOffset &item) {
        return item.renamed || seen.contains(item.name) ||
               IsSectionAssemblyName(item.name);
      };
      while (owner_position != names.begin() && is_placed(*owner_position))
        --owner_position;
      if (is_placed(*owner_position))
        continue;
    }
    const NamedOffset &owner = *owner_position;

    DrawingViewPlacement placement;
    placement.source_offset = offset;
    placement.name = owner.name;
    placement.renamed = owner.renamed;
    placement.name_offset = owner.offset;
    if (!ReadPlacementTransform(definition, offset, placement.model_to_view,
                                placement.translation, placement.scale)) {
      continue;
    }
    placement.outer_bounds = {{values[0], values[1]}, {values[2], values[3]}};
    placement.clip_bounds = {{values[4], values[5]}, {values[6], values[7]}};
    placement.center = {values[8], values[9]};
    ReadDisplayMode(definition, offset + 88u, placement);
    for (std::size_t k = 1u; k <= alternate_count; ++k)
      placements[placements.size() - k].alternate_position = true;
    seen.insert(placement.name);
    placements.push_back(std::move(placement));
    offset += 87u;
  }
  if (placements.empty()) {
    return Result<std::vector<DrawingViewPlacement>>::Err(
        "No confirmed drawing view placement records found in Definition");
  }
  return Result<std::vector<DrawingViewPlacement>>::Ok(std::move(placements));
}

Result<std::array<double, 8>> DrawingGeometryReader::ReadPrintLineWeights(
    std::span<const uint8_t> printing) {
  constexpr std::string_view kPrintDataClass = "uoPrintMainData_c";
  constexpr std::size_t kWeightsAfterPrinterName = 52u;
  const auto class_position =
      std::search(printing.begin(), printing.end(), kPrintDataClass.begin(),
                  kPrintDataClass.end());
  if (class_position == printing.end()) {
    return Result<std::array<double, 8>>::Err(
        "Printing does not declare uoPrintMainData_c");
  }
  const std::size_t printer_marker = static_cast<std::size_t>(
      std::distance(printing.begin(), class_position)) +
                                     kPrintDataClass.size();
  if (printer_marker + 4u > printing.size() ||
      !std::equal(
          kUtf16Marker.begin(), kUtf16Marker.end(),
          printing.begin() + static_cast<std::ptrdiff_t>(printer_marker))) {
    return Result<std::array<double, 8>>::Err(
        "Printing printer-name field is malformed");
  }
  const std::size_t printer_units = printing[printer_marker + 3u];
  const std::size_t printer_end = printer_marker + 4u + printer_units * 2u;
  const std::size_t weights_offset = printer_end + kWeightsAfterPrinterName;
  if (printer_units > 127u || weights_offset > printing.size() ||
      printing.size() - weights_offset < 8u * sizeof(double)) {
    return Result<std::array<double, 8>>::Err(
        "Printing line-weight table is truncated");
  }
  std::array<double, 8> weights{};
  for (std::size_t index = 0u; index < weights.size(); ++index) {
    weights[index] = ReadF64Le(printing, weights_offset + index * sizeof(double));
    if (!std::isfinite(weights[index]) || weights[index] < 1e-5 ||
        weights[index] > 0.01 ||
        (index > 0u && weights[index] <= weights[index - 1u])) {
      return Result<std::array<double, 8>>::Err(
          "Printing line-weight table is invalid");
    }
  }
  return Result<std::array<double, 8>>::Ok(weights);
}

Result<DrawingSheetGeometry> DrawingGeometryReader::ReadCachedSheet(
    std::span<const uint8_t> keywords, std::span<const uint8_t> definition,
    std::span<const uint8_t> vb_lists, std::span<const uint8_t> tables,
    std::string_view sheet_name, std::span<const uint8_t> display_lists,
    std::span<const SketchBitmapStream> sketch_bitmaps,
    std::span<const uint8_t> printing,
    std::span<const std::span<const uint8_t>> section_bodies) {
  const auto keyword_views = ParseKeywordViews(keywords, sheet_name);
  if (!keyword_views) {
    return Result<DrawingSheetGeometry>::Err(
        "Requested sheet was not found in KeyWords XML");
  }
  const std::vector<std::string> all_names(keyword_views->all.begin(),
                                           keyword_views->all.end());
  std::vector<std::string> section_assembly_names = FindSectionAssemblyNames(
      definition, keyword_views->sheet_names, keyword_views->sheet_name);
  const auto sheet_object_range = FindDrawingSheetRange(
      definition, keyword_views->sheet_names, keyword_views->sheet_name);
  std::vector<DrawingViewPlacement> placements;
  std::vector<CachedDrawingView> buckets;
  std::vector<std::string> views_by_order;
  std::map<std::string, internal::BrokenView> broken_views;
  std::set<std::string> outlined_views;
  std::vector<FaceTessellation> face_tessellations;
  std::vector<DrawingComponent> components;
  std::optional<DrawingMaterial> model_material;
  std::vector<DrawingSceneLight> scene_lights;
  std::multiset<std::string> display_arrowhead_object_ids;
  if (!all_names.empty()) {
    auto parsed_buckets = ReadViewBuckets(vb_lists);
    if (!parsed_buckets.ok()) {
      return Result<DrawingSheetGeometry>::Err(parsed_buckets.error());
    }
    buckets = std::move(parsed_buckets).value();
    // A sheet object can contain names of nested or referenced section
    // assemblies. Only a name backed by an actual uiViewBucket_c is a
    // drawing-view cache owner. Keeping an unrelated nested name can make it
    // steal the following placement merely because it is serialized closer.
    std::erase_if(section_assembly_names, [&](const std::string &name) {
      return std::none_of(
          buckets.begin(), buckets.end(),
          [&](const CachedDrawingView &bucket) { return bucket.name == name; });
    });
    std::vector<std::string> placement_names = all_names;
    placement_names.insert(placement_names.end(),
                           section_assembly_names.begin(),
                           section_assembly_names.end());
    auto parsed_placements = ReadViewPlacements(definition, placement_names);
    if (!parsed_placements.ok()) {
      return Result<DrawingSheetGeometry>::Err(parsed_placements.error());
    }
    placements = std::move(parsed_placements).value();
    views_by_order = ResolveViewBuckets(buckets, placements, *keyword_views);
    for (DrawingViewPlacement &placement : placements) {
      auto broken = internal::ReadBrokenView(definition, placement);
      if (broken && PrepareBrokenView(buckets, placements, placement, *broken))
        broken_views.emplace(placement.name, std::move(*broken));
    }
    if (!broken_views.empty()) {
      const auto more = ResolveViewBuckets(buckets, placements, *keyword_views);
      views_by_order.insert(views_by_order.end(), more.begin(), more.end());
    }
    const auto outlines = internal::ReadDetailOutlines(definition);
    for (DrawingViewPlacement &placement : placements) {
      const auto outline = internal::ClipToOutline(outlines, placement);
      if (outline && !outline->hidden)
        outlined_views.insert(placement.name);
    }
    auto parsed_faces = ReadFaceTessellations(vb_lists);
    if (parsed_faces.ok()) {
      face_tessellations = std::move(parsed_faces).value();
    }
    components = ReadComponents(vb_lists);
    model_material = ReadModelMaterial(vb_lists);
    scene_lights = ReadSceneLights(vb_lists);
  }

  DrawingSheetGeometry sheet;
  sheet.name = keyword_views->sheet_name;
  sheet.sheet_count = keyword_views->sheet_names.size();
  const auto [width, height] = FindStandardSheetSize(
      definition, keyword_views->sheet_names, keyword_views->sheet_name);
  sheet.width_m = width;
  sheet.height_m = height;
  if (!printing.empty()) {
    auto parsed_line_weights = ReadPrintLineWeights(printing);
    if (parsed_line_weights.ok()) {
      sheet.line_weights_m = std::move(parsed_line_weights).value();
    }
  }
  const int visible_line_weight =
      FindConfiguredLineWeight(definition, "Visible").value_or(2);
  const int hidden_line_weight =
      FindConfiguredLineWeight(definition, "Hidden").value_or(0);
  const int tangent_line_weight =
      FindConfiguredLineWeight(definition, "TanVisible").value_or(0);
  const int hatch_line_weight =
      FindConfiguredLineWeight(definition, "Crosshatch").value_or(0);
  std::vector<Line2D> section_hatch_lines;
  struct OutlinedView {
    DrawingViewPlacement placement;
    /// Empty when they are not known.
    std::vector<FaceTessellation> faces;
  };
  std::vector<OutlinedView> drawn_outlined_views;
  // Every sheet object contains the pictures of its sheet and its format.
  const std::span<const uint8_t> sheet_object =
      sheet_object_range ? definition.subspan(sheet_object_range->first,
                                              sheet_object_range->second -
                                                  sheet_object_range->first)
                         : definition;
  for (RasterImage2D &image : ReadSketchBitmaps(sheet_object, sketch_bitmaps))
    sheet.entities.emplace_back(std::move(image));
  const std::set<std::string> selected(keyword_views->selected.begin(),
                                       keyword_views->selected.end());
  std::set<std::string> selected_placement_names(selected.begin(),
                                                 selected.end());
  selected_placement_names.insert(section_assembly_names.begin(),
                                  section_assembly_names.end());
  std::vector<TextAnnotation> display_text;
  std::vector<uint32_t> display_object_ids;
  auto parsed_object_ids = ReadDisplayObjectIds(
      definition, keyword_views->sheet_names, keyword_views->sheet_name);
  if (parsed_object_ids.ok()) {
    display_object_ids = std::move(parsed_object_ids).value();
  }
  struct PlacedView {
    /// A piece of a broken view, otherwise the same as `whole`.
    DrawingViewPlacement placement;
    const DrawingViewPlacement *whole;
  };
  std::vector<PlacedView> placed_views;
  for (const DrawingViewPlacement &whole : placements) {
    const auto broken = broken_views.find(whole.name);
    if (broken == broken_views.end()) {
      placed_views.push_back({whole, &whole});
      continue;
    }
    for (const internal::ViewPiece &piece : broken->second.pieces) {
      PlacedView &view = placed_views.emplace_back(PlacedView{whole, &whole});
      view.placement.clip_bounds = view.placement.outer_bounds = piece.bounds;
      view.placement.translation.x += piece.shift.x;
      view.placement.translation.y += piece.shift.y;
    }
  }
  const auto report = [](std::vector<std::string> &views,
                         const std::string &name) {
    if (std::find(views.begin(), views.end(), name) == views.end())
      views.push_back(name);
  };
  for (const auto &[placement, whole] : placed_views) {
    if (sheet_object_range &&
        (placement.source_offset < sheet_object_range->first ||
         placement.source_offset >= sheet_object_range->second)) {
      continue;
    }
    if (!selected_placement_names.contains(placement.name) &&
        !(placement.renamed && sheet_object_range))
      continue;
    const auto found_bucket = std::find_if(buckets.begin(), buckets.end(),
                                           [&](const CachedDrawingView &item) {
                                             return item.name == placement.name;
                                           });
    CachedDrawingView *bucket =
        found_bucket == buckets.end() ? nullptr : &*found_bucket;
    // Array order is not a relationship: omitted, suppressed, or section
    // views make the placement and cache arrays diverge. Emit a bucket only
    // when its serialized reference equals the owning placement name.
    CachedDrawingView view_from_faces;
    // The code below adds edges to the bucket, but every piece needs its own.
    if (bucket != nullptr && broken_views.contains(placement.name)) {
      view_from_faces = *bucket;
      bucket = &view_from_faces;
    }
    const DrawingViewPlacement *const whole_view = whole;
    std::vector<FaceTessellation> model_faces;
    const auto document = keyword_views->documents.find(placement.name);
    const std::string_view view_document =
        document != keyword_views->documents.end()
            ? std::string_view(document->second)
            : std::string_view();
    const auto faces_filling_view = [&] {
      return FacesFillingView(*whole_view, face_tessellations, components,
                              view_document);
    };
    if (bucket == nullptr || !HasUsableEdges(placement, *bucket)) {
      const Rect2 &clip = placement.clip_bounds;
      if (placement.display_mode == DrawingDisplayMode::kShaded &&
          clip.max.x > 0.0 && clip.max.y > 0.0 && clip.min.x < width &&
          clip.min.y < height)
        model_faces = faces_filling_view();
      if (model_faces.empty()) {
        report(sheet.views_without_edges, placement.name);
        continue;
      }
      const auto &m = placement.model_to_view;
      view_from_faces.name = placement.name;
      view_from_faces.direction = {m[6], m[7], m[8]};
      view_from_faces.scale_denominator = 1.0 / placement.scale;
      if (!placement.shaded_without_edges)
        view_from_faces.source_lines =
            internal::FindFaceEdges(model_faces, {m[2], m[5], m[8]});
      bucket = &view_from_faces;
    }
    if (std::find(views_by_order.begin(), views_by_order.end(),
                  placement.name) != views_by_order.end())
      report(sheet.views_matched_by_order, placement.name);
    std::optional<std::vector<FaceTessellation>> assembly_faces =
        model_faces.empty()
            ? FacesForAssemblyView(face_tessellations, components, *bucket)
            : std::optional(std::move(model_faces));
    bool faces_are_known = assembly_faces.has_value();
    std::vector<FaceTessellation> view_faces =
        faces_are_known ? std::move(*assembly_faces)
                        : FacesForView(face_tessellations, *bucket, buckets);
    // The cache can lack edges, for example of rounded ends. Its bounds are
    // then smaller than the model.
    if (view_faces.empty() &&
        placement.display_mode == DrawingDisplayMode::kShaded &&
        !bucket->on_sheet && !placement.alternate_position) {
      view_faces = faces_filling_view();
      if (view_faces.empty()) {
        const auto value_of = [&](const auto &values) {
          const auto item = values.find(placement.name);
          return item == values.end() ? std::string_view()
                                      : std::string_view(item->second);
        };
        view_faces = FacesOfConfiguration(
            face_tessellations, components, value_of(keyword_views->documents),
            value_of(keyword_views->configurations));
      }
      faces_are_known = !view_faces.empty();
    }
    if (outlined_views.contains(placement.name))
      drawn_outlined_views.push_back(
          {placement,
           faces_are_known ? view_faces : std::vector<FaceTessellation>{}});
    // Without a readable display mode, a bucket containing both the suppressed
    // edge cache and owned face tessellation is taken for a shaded view.
    const DrawingDisplayMode display_mode = placement.display_mode.value_or(
        bucket->has_suppressed_edge_cache && !view_faces.empty()
            ? DrawingDisplayMode::kShaded
            : DrawingDisplayMode::kHiddenLinesVisible);
    const bool remove_hidden_edges =
        display_mode == DrawingDisplayMode::kHiddenLinesRemoved ||
        display_mode == DrawingDisplayMode::kShaded;
    // Where hidden edges are removed, or with a suppressed edge cache,
    // SolidWorks has already sorted the hidden edges out. The active ones are
    // visible, and more precisely so than a depth test against the coarse face
    // tessellation can tell. That one does not know the cut of sections either.
    // Shaded views without the cache contain all edges. Older versions sort
    // them into lists, but the list of visible edges contains hidden ones
    // there.
    if (bucket->edges_are_sorted &&
        display_mode == DrawingDisplayMode::kShaded) {
      bucket->edges_are_sorted = false;
      for (Line3D &edge : bucket->source_lines) {
        if (edge.source_record_type == 0x33u)
          edge.source_record_type = 0x21u;
      }
    }
    const bool edges_are_visible =
        bucket->edges_are_sorted ||
        display_mode == DrawingDisplayMode::kWireframe ||
        (remove_hidden_edges && bucket->has_suppressed_edge_cache &&
         !bucket->only_suppressed_edges) ||
        placement.display_mode == DrawingDisplayMode::kHiddenLinesRemoved;
    // Record 0x31 is a silhouette. Where hidden edges are removed, all of them
    // are visible. Where they are shown, the record does not tell whether it is
    // hidden, but the faces do. The model can be stored with and without a
    // break-out. The silhouette is visible if it is so in all of them.
    std::vector<FaceOccluder> silhouette_occluders;
    if (placement.display_mode == DrawingDisplayMode::kHiddenLinesVisible &&
        !bucket->on_sheet) {
      for (const auto &model : ModelsFillingView(
               *whole_view, face_tessellations, components, view_document))
        silhouette_occluders.emplace_back(model, placement.model_to_view);
    }
    const auto is_hidden_silhouette = [&](const Line3D &edge) {
      const auto hides = [&](FaceOccluder &occluder) {
        double hidden_fraction = 0.0;
        for (const LineVisibilitySpan &span : occluder.Split(edge)) {
          if (span.hidden)
            hidden_fraction += span.end_fraction - span.start_fraction;
        }
        return hidden_fraction >= 0.5;
      };
      return silhouette_occluders.empty() ||
             std::any_of(silhouette_occluders.begin(),
                         silhouette_occluders.end(), hides);
    };
    const auto is_cached_hidden = [&](const Line3D &edge) {
      return edge.source_record_type == 0x33u ||
             (edge.source_record_type == 0x31u &&
              !(remove_hidden_edges && placement.display_mode.has_value()) &&
              is_hidden_silhouette(edge));
    };
    // The faces of the view are not always known, but the models that fill it.
    // An edge of a break-out is only visible in the model that has it, so the
    // one that hides the least counts. A single model does not tell what the
    // break-out uncovers.
    std::vector<Vec2> break_out;
    if (silhouette_occluders.size() == 1u) {
      for (const auto *lines : {&bucket->break_out_lines, &bucket->hatch_lines})
        for (const Line3D &line : *lines)
          for (const Vec3 point : {line.start, line.end})
            break_out.push_back(
                {ColumnDot(placement.model_to_view, 0u, point),
                 ColumnDot(placement.model_to_view, 1u, point)});
    }
    const auto split_by_filling_models = [&](const Line3D &edge) {
      const Vec3 middle{(edge.start.x + edge.end.x) / 2.0,
                        (edge.start.y + edge.end.y) / 2.0,
                        (edge.start.z + edge.end.z) / 2.0};
      std::vector<LineVisibilitySpan> least = {{0.0, 1.0, false}};
      if (IsWithinHull(break_out,
                       {ColumnDot(placement.model_to_view, 0u, middle),
                        ColumnDot(placement.model_to_view, 1u, middle)}))
        return least;
      // The mesh is coarser than the edge, for example of a hole, and can cover
      // it. An edge next to a visible place is visible.
      constexpr double kMeshToleranceM = 2e-4;
      const Vec3 along{edge.end.x - edge.start.x, edge.end.y - edge.start.y,
                       edge.end.z - edge.start.z};
      const double along_x = ColumnDot(placement.model_to_view, 0u, along);
      const double along_y = ColumnDot(placement.model_to_view, 1u, along);
      const double length = std::hypot(along_x, along_y);
      if (length == 0.0)
        return least;
      const auto &matrix = placement.model_to_view;
      const auto shifted = [&](Vec3 point, double distance) {
        const double x = -along_y / length * distance;
        const double y = along_x / length * distance;
        return Vec3{point.x + matrix[0] * x + matrix[1] * y,
                    point.y + matrix[3] * x + matrix[4] * y,
                    point.z + matrix[6] * x + matrix[7] * y};
      };
      double least_hidden = std::numeric_limits<double>::infinity();
      for (FaceOccluder &occluder : silhouette_occluders) {
        for (const double distance : {0.0, kMeshToleranceM, -kMeshToleranceM}) {
          Line3D line = edge;
          line.start = shifted(edge.start, distance);
          line.end = shifted(edge.end, distance);
          auto spans = occluder.Split(line);
          double hidden = 0.0;
          for (const LineVisibilitySpan &span : spans)
            hidden +=
                span.hidden ? span.end_fraction - span.start_fraction : 0.0;
          if (hidden < least_hidden) {
            least_hidden = hidden;
            least = std::move(spans);
          }
        }
      }
      return least;
    };
    // The cache of some shaded sections contains only the hatch. The edges are
    // those of the cut body, which are then tested against the faces.
    std::size_t hatch_only_lines = 0u;
    if (display_mode == DrawingDisplayMode::kShaded && !edges_are_visible &&
        !placement.shaded_without_edges && !view_faces.empty() &&
        !section_bodies.empty() && !bucket->on_sheet &&
        std::find(section_assembly_names.begin(), section_assembly_names.end(),
                  placement.name) != section_assembly_names.end() &&
        internal::IsHatchOnly(bucket->source_lines, bucket->direction)) {
      std::vector<std::vector<internal::SectionEdge>> matches;
      for (const std::span<const uint8_t> stream : section_bodies) {
        auto edges = internal::ReadSectionEdges(stream);
        if (edges && internal::BoundsHatch(*edges, bucket->source_lines))
          matches.push_back(std::move(*edges));
      }
      if (matches.size() == 1u) {
        hatch_only_lines = bucket->source_lines.size();
        for (std::size_t index = 0u; index < matches.front().size(); ++index) {
          const internal::SectionEdge &edge = matches.front()[index];
          for (std::size_t point = 1u; point < edge.points.size(); ++point)
            bucket->source_lines.push_back(
                {edge.points[point - 1u], edge.points[point], index,
                 static_cast<uint8_t>(edge.tangent ? 0x23u : 0x21u)});
        }
      }
    }
    if (placement.display_mode == DrawingDisplayMode::kHiddenLinesVisible &&
        !bucket->only_suppressed_edges && !bucket->on_sheet)
      RestoreUncoveredEdges(placement, *bucket);
    const std::size_t view_entity_begin = sheet.entities.size();
    if (placement.alternate_position) {
      // SolidWorks draws all visible edges as thin phantom lines below the view
      // that it belongs to.
      for (const Line3D &edge : bucket->source_lines) {
        if (is_cached_hidden(edge))
          continue;
        const auto to_sheet = [&](Vec3 point) {
          return Vec2{
              placement.scale * ColumnDot(placement.model_to_view, 0u, point) +
                  placement.translation.x,
              placement.scale * ColumnDot(placement.model_to_view, 1u, point) +
                  placement.translation.y};
        };
        LineStyle style;
        style.pattern = LinePattern::kPhantom;
        sheet.entities.emplace_back(Line2D{to_sheet(edge.start),
                                           to_sheet(edge.end), style,
                                           "Contents/VBLists/uiViewBucket_c"});
      }
      continue;
    }

    if (bucket->on_sheet) {
      for (const Line3D &edge : bucket->source_lines) {
        const bool hidden = is_cached_hidden(edge);
        if (hidden && remove_hidden_edges)
          continue;
        LineStyle style;
        style.pattern = hidden ? LinePattern::kHidden : LinePattern::kSolid;
        style.source_line_weight =
            hidden ? hidden_line_weight : visible_line_weight;
        const auto to_sheet = [&](Vec3 point) {
          return Vec2{point.x + placement.center.x,
                      point.y + placement.center.y};
        };
        sheet.entities.emplace_back(
            Line2D{to_sheet(edge.start), to_sheet(edge.end), style,
                   "Contents/VBLists/uiViewBucket_c/" + placement.name +
                       "/offset=" + std::to_string(edge.source_offset)});
      }
      continue;
    }

    // Definition stores the sheet-space translation of the projected model
    // origin. Do not recenter the cached-edge bounding box: asymmetric views
    // (notably isometric views) then move away from their SolidWorks position
    // and may overlap tables even though the scale and matrix are correct.
    auto project = [&](Vec3 point) {
      return Vec2{
          placement.scale * ColumnDot(placement.model_to_view, 0u, point) +
              placement.translation.x,
          placement.scale * ColumnDot(placement.model_to_view, 1u, point) +
              placement.translation.y};
    };
    if (display_mode == DrawingDisplayMode::kShaded && !view_faces.empty()) {
      Rect2 shaded_bounds = placement.clip_bounds;
      struct ShadedTriangle {
        std::array<Vec2, 3> points;
        std::array<double, 3> depths;
        std::array<Channels, 3> colours;
        double opacity = 1.0;
      };
      std::vector<ShadedTriangle> projected_faces;
      std::vector<DrawingSceneLight> view_lights = scene_lights;
      for (DrawingSceneLight &light : view_lights) {
        if (light.fixed_to_model)
          light.direction = {
              ColumnDot(placement.model_to_view, 0u, light.direction),
              ColumnDot(placement.model_to_view, 1u, light.direction),
              ColumnDot(placement.model_to_view, 2u, light.direction)};
      }
      const bool lit =
          std::any_of(scene_lights.begin(), scene_lights.end(),
                      [](const DrawingSceneLight &light) {
                        return light.enabled &&
                               light.kind == DrawingLightKind::kDirectional;
                      });
      Rect2 projected_face_bounds;
      bool has_projected_face_bounds = false;
      for (const FaceTessellation &face : view_faces) {
        for (const std::array<uint32_t, 3> &indices : face.triangles) {
          if (indices[0] >= face.vertices.size() ||
              indices[1] >= face.vertices.size() ||
              indices[2] >= face.vertices.size()) {
            continue;
          }
          const Vec3 a = face.vertices[indices[0]];
          const Vec3 b = face.vertices[indices[1]];
          const Vec3 c = face.vertices[indices[2]];
          const std::array<Vec2, 3> points = {project(a), project(b),
                                              project(c)};
          const double signed_area =
              (points[1].x - points[0].x) * (points[2].y - points[0].y) -
              (points[1].y - points[0].y) * (points[2].x - points[0].x);
          if (std::abs(signed_area) < 1e-14)
            continue;
          const auto clipped_triangles =
              ClipTriangleToRect(points, placement.clip_bounds);
          if (clipped_triangles.empty())
            continue;
          for (const auto &clipped : clipped_triangles) {
            for (const Vec2 point : clipped) {
              if (!has_projected_face_bounds) {
                projected_face_bounds = {point, point};
                has_projected_face_bounds = true;
              }
              projected_face_bounds.min.x =
                  std::min(projected_face_bounds.min.x, point.x);
              projected_face_bounds.min.y =
                  std::min(projected_face_bounds.min.y, point.y);
              projected_face_bounds.max.x =
                  std::max(projected_face_bounds.max.x, point.x);
              projected_face_bounds.max.y =
                  std::max(projected_face_bounds.max.y, point.y);
            }
          }

          const Vec3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
          const Vec3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
          const Vec3 normal{ab.y * ac.z - ab.z * ac.y,
                            ab.z * ac.x - ab.x * ac.z,
                            ab.x * ac.y - ab.y * ac.x};
          const double normal_length = std::sqrt(
              normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
          std::array<Channels, 3> colours{};
          if (normal_length > 0.0) {
            const auto in_view = [&](Vec3 vector) {
              return Vec3{ColumnDot(placement.model_to_view, 0u, vector),
                          ColumnDot(placement.model_to_view, 1u, vector),
                          ColumnDot(placement.model_to_view, 2u, vector)};
            };
            const Vec3 flat =
                in_view({normal.x / normal_length, normal.y / normal_length,
                         normal.z / normal_length});
            // SolidWorks' shaded cache contains closed-body back faces as well
            // as the sheet-facing surface. SVG has no depth buffer, so drawing
            // both makes rear panels bleed through the model even after an
            // average-depth sort. Cull triangles facing away from the sheet,
            // matching the back-face stage of the native 3D renderer.
            if (flat.z < 0.0)
              continue;
            const std::optional<DrawingMaterial> &material =
                face.material ? face.material : model_material;
            for (std::size_t corner = 0; corner < colours.size(); ++corner) {
              if (!lit || !material) {
                colours[corner].fill((0.88 + 0.28 * flat.z) * 0xD9 / 255.0);
                continue;
              }
              Vec3 unit = flat;
              if (indices[corner] < face.normals.size()) {
                const Vec3 stored = in_view(face.normals[indices[corner]]);
                const double length = std::hypot(stored.x, stored.y, stored.z);
                const double side =
                    stored.x * flat.x + stored.y * flat.y + stored.z * flat.z;
                if (length > 0.5 && side != 0.0) {
                  const double scale = std::copysign(1.0 / length, side);
                  unit = {stored.x * scale, stored.y * scale, stored.z * scale};
                }
              }
              colours[corner] = Illuminate(*material, unit, view_lights);
            }
          }
          projected_faces.push_back(ShadedTriangle{
              points,
              {ColumnDot(placement.model_to_view, 2u, a),
               ColumnDot(placement.model_to_view, 2u, b),
               ColumnDot(placement.model_to_view, 2u, c)},
              colours,
              1.0 - (face.material ? face.material->transparency : 0.0)});
        }
      }

      // The faces of parts can include geometry that the view does not show.
      // The active edge cache still gives us the visible silhouette. Select the
      // edge cluster intersecting the projected face region and constrain
      // shaded pixels to its bounds; the Definition clip rectangle is
      // intentionally much looser. The faces of assemblies are known exactly,
      // and so are those of a model that fills the view.
      if (faces_are_known && has_projected_face_bounds) {
        shaded_bounds = projected_face_bounds;
      } else if (has_projected_face_bounds) {
        Rect2 edge_bounds;
        bool has_edge_bounds = false;
        for (const Line3D &source : bucket->source_lines) {
          Vec2 start = project(source.start);
          Vec2 end = project(source.end);
          if (!ClipLine(projected_face_bounds, start, end))
            continue;
          if (!has_edge_bounds) {
            edge_bounds = {start, start};
            has_edge_bounds = true;
          }
          edge_bounds.min.x = std::min({edge_bounds.min.x, start.x, end.x});
          edge_bounds.min.y = std::min({edge_bounds.min.y, start.y, end.y});
          edge_bounds.max.x = std::max({edge_bounds.max.x, start.x, end.x});
          edge_bounds.max.y = std::max({edge_bounds.max.y, start.y, end.y});
        }
        if (has_edge_bounds) {
          constexpr double kSilhouettePaddingM = 5e-4;
          shaded_bounds.min.x =
              std::max(placement.clip_bounds.min.x,
                       edge_bounds.min.x - kSilhouettePaddingM);
          shaded_bounds.min.y =
              std::max(placement.clip_bounds.min.y,
                       edge_bounds.min.y - kSilhouettePaddingM);
          shaded_bounds.max.x =
              std::min(placement.clip_bounds.max.x,
                       edge_bounds.max.x + kSilhouettePaddingM);
          shaded_bounds.max.y =
              std::min(placement.clip_bounds.max.y,
                       edge_bounds.max.y + kSilhouettePaddingM);
        }
      }

      // SVG has no per-pixel depth buffer. Average-depth painter sorting leaks
      // large rear faces through intersecting assembly parts, so rasterise only
      // the shaded fill into one transparent image. Cached edges, annotations
      // and dimensions remain vector entities drawn above this layer.
      const double raster_width_m = shaded_bounds.max.x - shaded_bounds.min.x;
      const double raster_height_m = shaded_bounds.max.y - shaded_bounds.min.y;
      if (!projected_faces.empty() && raster_width_m > 0.0 &&
          raster_height_m > 0.0) {
        constexpr double kPixelsPerMetre = 4000.0;
        constexpr uint32_t kMaximumRasterSide = 2048u;
        const uint32_t pixel_width = std::clamp(
            static_cast<uint32_t>(std::ceil(raster_width_m * kPixelsPerMetre)),
            1u, kMaximumRasterSide);
        const uint32_t pixel_height = std::clamp(
            static_cast<uint32_t>(std::ceil(raster_height_m * kPixelsPerMetre)),
            1u, kMaximumRasterSide);
        const std::size_t pixel_count =
            static_cast<std::size_t>(pixel_width) * pixel_height;
        std::vector<double> depth_buffer(
            pixel_count, -std::numeric_limits<double>::infinity());
        std::vector<uint8_t> rgba(pixel_count * 4u, 0u);
        bool wrote_pixel = false;
        const auto to_pixel = [&](Vec2 point) {
          return Vec2{
              (point.x - shaded_bounds.min.x) / raster_width_m * pixel_width,
              (shaded_bounds.max.y - point.y) / raster_height_m * pixel_height};
        };
        for (const ShadedTriangle &triangle : projected_faces) {
          const std::array<Vec2, 3> pixels = {to_pixel(triangle.points[0]),
                                              to_pixel(triangle.points[1]),
                                              to_pixel(triangle.points[2])};
          const double denominator =
              (pixels[1].y - pixels[2].y) * (pixels[0].x - pixels[2].x) +
              (pixels[2].x - pixels[1].x) * (pixels[0].y - pixels[2].y);
          if (std::abs(denominator) < 1e-12)
            continue;
          const int min_x =
              std::max(0, static_cast<int>(std::floor(std::min(
                              {pixels[0].x, pixels[1].x, pixels[2].x}))));
          const int max_x =
              std::min(static_cast<int>(pixel_width) - 1,
                       static_cast<int>(std::ceil(
                           std::max({pixels[0].x, pixels[1].x, pixels[2].x}))));
          const int min_y =
              std::max(0, static_cast<int>(std::floor(std::min(
                              {pixels[0].y, pixels[1].y, pixels[2].y}))));
          const int max_y =
              std::min(static_cast<int>(pixel_height) - 1,
                       static_cast<int>(std::ceil(
                           std::max({pixels[0].y, pixels[1].y, pixels[2].y}))));
          for (int y = min_y; y <= max_y; ++y) {
            for (int x = min_x; x <= max_x; ++x) {
              const double sample_x = static_cast<double>(x) + 0.5;
              const double sample_y = static_cast<double>(y) + 0.5;
              const double weight0 =
                  ((pixels[1].y - pixels[2].y) * (sample_x - pixels[2].x) +
                   (pixels[2].x - pixels[1].x) * (sample_y - pixels[2].y)) /
                  denominator;
              const double weight1 =
                  ((pixels[2].y - pixels[0].y) * (sample_x - pixels[2].x) +
                   (pixels[0].x - pixels[2].x) * (sample_y - pixels[2].y)) /
                  denominator;
              const double weight2 = 1.0 - weight0 - weight1;
              if (weight0 < -1e-9 || weight1 < -1e-9 || weight2 < -1e-9) {
                continue;
              }
              if (placement.round_clip &&
                  !IsInEllipse(placement.clip_bounds,
                               {shaded_bounds.min.x +
                                    sample_x / pixel_width * raster_width_m,
                                shaded_bounds.max.y -
                                    sample_y / pixel_height * raster_height_m}))
                continue;
              const double depth = weight0 * triangle.depths[0] +
                                   weight1 * triangle.depths[1] +
                                   weight2 * triangle.depths[2];
              const std::size_t pixel =
                  static_cast<std::size_t>(y) * pixel_width +
                  static_cast<std::size_t>(x);
              if (depth <= depth_buffer[pixel])
                continue;
              depth_buffer[pixel] = depth;
              const std::size_t rgba_offset = pixel * 4u;
              for (std::size_t channel = 0; channel < 3u; ++channel) {
                const double value = weight0 * triangle.colours[0][channel] +
                                     weight1 * triangle.colours[1][channel] +
                                     weight2 * triangle.colours[2][channel];
                rgba[rgba_offset + channel] = static_cast<uint8_t>(
                    std::clamp(std::round(value * 255.0), 0.0, 255.0));
              }
              rgba[rgba_offset + 3u] = static_cast<uint8_t>(
                  std::clamp(std::round(triangle.opacity * 255.0), 0.0, 255.0));
              wrote_pixel = true;
            }
          }
        }
        if (wrote_pixel) {
          sheet.entities.emplace_back(
              RasterImage2D{shaded_bounds.min, raster_width_m, raster_height_m,
                            pixel_width, pixel_height, std::move(rgba),
                            "Contents/VBLists/uoTempFaceTessData_c/z-buffer/" +
                                placement.name,
                            {}});
        }
      }
    }
    const auto add_thin_lines = [&](const std::vector<Line3D> &lines,
                                    std::string_view kind) {
      LineStyle style;
      style.source_line_weight = hatch_line_weight;
      for (const Line3D &line : lines) {
        Vec2 start = project(line.start);
        Vec2 end = project(line.end);
        if (ClipToView(placement, start, end))
          section_hatch_lines.push_back(Line2D{
              start, end, style,
              "Contents/VBLists/" + std::string(kind) + "/" + placement.name});
      }
    };
    add_thin_lines(bucket->break_out_lines, "break-out");
    if (!bucket->hatch_lines.empty()) {
      add_thin_lines(bucket->hatch_lines, "hatch");
    } else if (std::find(section_assembly_names.begin(),
                         section_assembly_names.end(),
                         placement.name) != section_assembly_names.end()) {
      // The cut faces of a section view are the ones nearest to the observer,
      // in the plane that also limits its edges.
      std::size_t object_begin = 0u;
      for (const DrawingViewPlacement &other : placements) {
        if (other.source_offset < placement.source_offset)
          object_begin = std::max(
              object_begin, static_cast<std::size_t>(other.source_offset));
      }
      const auto hatch = internal::ReadSectionHatch(
          definition, object_begin,
          static_cast<std::size_t>(placement.source_offset));
      constexpr double kPlaneToleranceM = 1e-6;
      const auto depth = [&](Vec3 point) {
        return ColumnDot(placement.model_to_view, 2u, point);
      };
      double cut_depth = -std::numeric_limits<double>::infinity();
      double edge_depth = cut_depth;
      for (const FaceTessellation &face : view_faces) {
        for (const Vec3 vertex : face.vertices)
          cut_depth = std::max(cut_depth, depth(vertex));
      }
      for (const Line3D &edge : bucket->source_lines)
        edge_depth =
            std::max({edge_depth, depth(edge.start), depth(edge.end)});
      std::vector<std::array<Vec2, 3>> cut_triangles;
      if (hatch && std::abs(cut_depth - edge_depth) <= kPlaneToleranceM) {
        for (const FaceTessellation &face : view_faces) {
          for (const std::array<uint32_t, 3> &indices : face.triangles) {
            if (std::all_of(indices.begin(), indices.end(),
                            [&](uint32_t vertex) {
                              return vertex < face.vertices.size() &&
                                     cut_depth - depth(face.vertices[vertex]) <=
                                         kPlaneToleranceM;
                            })) {
              cut_triangles.push_back({project(face.vertices[indices[0]]),
                                       project(face.vertices[indices[1]]),
                                       project(face.vertices[indices[2]])});
            }
          }
        }
      }
      if (!cut_triangles.empty()) {
        LineStyle style;
        style.source_line_weight = hatch_line_weight;
        for (auto [start, end] : internal::HatchTriangles(
                 *hatch, {placement.translation.x, placement.translation.y},
                 cut_triangles)) {
          if (ClipToView(placement, start, end)) {
            section_hatch_lines.push_back(
                Line2D{start, end, style,
                       "Contents/Definition/moHatchOverrideEntry_c/" +
                           placement.name});
          }
        }
      }
    }
    // A visible tangent transition can occur once on each side of a thin
    // member. In a normal projection the two model edges collapse to the same
    // short paper-space segment. SolidWorks emits that connector once with
    // the TanVisible line font; emitting both cached 0x23 records makes it a
    // heavy solid stroke. Keep this deliberately conservative: long
    // coincident outlines are ordinary silhouette geometry.
    constexpr double kMinimumVisibilitySpanM = 1e-5;
    constexpr double kCoincidentEdgeToleranceM = 1e-8;
    constexpr double kMaximumTangentConnectorLengthM = 5e-4;
    std::map<std::array<int64_t, 4>, std::vector<std::size_t>>
        short_coincident_edges;
    const double largest_direction_component =
        std::max({std::abs(bucket->direction.x),
                  std::abs(bucket->direction.y),
                  std::abs(bucket->direction.z)});
    if (largest_direction_component < 0.999) {
      const auto quantize = [](double value) {
        return static_cast<int64_t>(
            std::llround(value / kCoincidentEdgeToleranceM));
      };
      for (std::size_t source_index = 0u;
           source_index < bucket->source_lines.size(); ++source_index) {
        const Line3D &source = bucket->source_lines[source_index];
        if (source.source_record_type != 0x23u)
          continue;
        Vec2 start = project(source.start);
        Vec2 end = project(source.end);
        const double length = std::hypot(end.x - start.x, end.y - start.y);
        if (length < kMinimumVisibilitySpanM ||
            length > kMaximumTangentConnectorLengthM) {
          continue;
        }
        std::array<int64_t, 2> start_key = {quantize(start.x),
                                             quantize(start.y)};
        std::array<int64_t, 2> end_key = {quantize(end.x), quantize(end.y)};
        if (end_key < start_key)
          std::swap(start_key, end_key);
        short_coincident_edges[{start_key[0], start_key[1], end_key[0],
                                end_key[1]}]
            .push_back(source_index);
      }
    }
    std::set<std::size_t> tangent_edge_representatives;
    std::set<std::size_t> duplicate_tangent_edges;
    for (const auto &[key, indices] : short_coincident_edges) {
      (void)key;
      if (indices.size() != 2u)
        continue;
      tangent_edge_representatives.insert(indices.front());
      duplicate_tangent_edges.insert(indices.back());
    }

    // Face tables in assembly drawings do not yet expose their owning body.
    // Recover a conservative approximation from the cached edge topology:
    // edges whose 3D endpoints join belong to one closed member. A projected
    // convex-boundary edge of such a member is its local silhouette. Preserve
    // it when the unowned face pool incorrectly hides the complete edge.
    std::vector<std::size_t> edge_parents(bucket->source_lines.size());
    for (std::size_t index = 0u; index < edge_parents.size(); ++index)
      edge_parents[index] = index;
    const auto find_parent = [&](std::size_t index) {
      while (edge_parents[index] != index) {
        edge_parents[index] = edge_parents[edge_parents[index]];
        index = edge_parents[index];
      }
      return index;
    };
    const auto join_edges = [&](std::size_t left, std::size_t right) {
      const std::size_t left_root = find_parent(left);
      const std::size_t right_root = find_parent(right);
      if (left_root != right_root)
        edge_parents[right_root] = left_root;
    };
    constexpr double kTopologyEndpointToleranceM = 1e-7;
    const auto endpoint_key = [](Vec3 point) {
      return std::array<int64_t, 3>{
          static_cast<int64_t>(
              std::llround(point.x / kTopologyEndpointToleranceM)),
          static_cast<int64_t>(
              std::llround(point.y / kTopologyEndpointToleranceM)),
          static_cast<int64_t>(
              std::llround(point.z / kTopologyEndpointToleranceM))};
    };
    std::map<std::array<int64_t, 3>, std::size_t> endpoint_owner;
    for (std::size_t index = 0u; index < bucket->source_lines.size(); ++index) {
      const Line3D &line = bucket->source_lines[index];
      for (const Vec3 endpoint : {line.start, line.end}) {
        const auto [iterator, inserted] =
            endpoint_owner.emplace(endpoint_key(endpoint), index);
        if (!inserted)
          join_edges(index, iterator->second);
      }
    }
    std::map<std::size_t, std::vector<std::size_t>> connected_edges;
    for (std::size_t index = 0u; index < bucket->source_lines.size(); ++index)
      connected_edges[find_parent(index)].push_back(index);
    const auto projected_turn = [](Vec2 origin, Vec2 first, Vec2 second) {
      return (first.x - origin.x) * (second.y - origin.y) -
             (first.y - origin.y) * (second.x - origin.x);
    };
    const auto point_on_segment = [](Vec2 point, Vec2 start, Vec2 end) {
      const double dx = end.x - start.x;
      const double dy = end.y - start.y;
      const double length_squared = dx * dx + dy * dy;
      if (length_squared <= 1e-24)
        return std::hypot(point.x - start.x, point.y - start.y);
      const double fraction = std::clamp(
          ((point.x - start.x) * dx + (point.y - start.y) * dy) /
              length_squared,
          0.0, 1.0);
      return std::hypot(point.x - (start.x + fraction * dx),
                        point.y - (start.y + fraction * dy));
    };
    std::set<std::size_t> local_silhouette_edges;
    for (const auto &[root, indices] : connected_edges) {
      (void)root;
      // A standalone polyline has no closed-body silhouette. Requiring several
      // joined edges also avoids promoting isolated construction geometry.
      if (indices.size() < 8u)
        continue;
      std::vector<Vec2> points;
      for (const std::size_t index : indices) {
        points.push_back(project(bucket->source_lines[index].start));
        points.push_back(project(bucket->source_lines[index].end));
      }
      std::sort(points.begin(), points.end(), [](Vec2 left, Vec2 right) {
        return left.x < right.x || (left.x == right.x && left.y < right.y);
      });
      points.erase(std::unique(points.begin(), points.end(), [](Vec2 left,
                                                                Vec2 right) {
                     return left.x == right.x && left.y == right.y;
                   }),
                   points.end());
      if (points.size() < 3u)
        continue;
      std::vector<Vec2> hull;
      hull.reserve(points.size() * 2u);
      for (const Vec2 point : points) {
        while (hull.size() >= 2u &&
               projected_turn(hull[hull.size() - 2u], hull.back(), point) <=
                   0.0) {
          hull.pop_back();
        }
        hull.push_back(point);
      }
      const std::size_t lower_size = hull.size();
      for (auto iterator = points.rbegin() + 1u; iterator != points.rend();
           ++iterator) {
        while (hull.size() > lower_size &&
               projected_turn(hull[hull.size() - 2u], hull.back(), *iterator) <=
                   0.0) {
          hull.pop_back();
        }
        hull.push_back(*iterator);
      }
      hull.pop_back();
      for (const std::size_t index : indices) {
        const Vec2 start = project(bucket->source_lines[index].start);
        const Vec2 end = project(bucket->source_lines[index].end);
        for (std::size_t side = 0u; side < hull.size(); ++side) {
          const Vec2 side_start = hull[side];
          const Vec2 side_end = hull[(side + 1u) % hull.size()];
          if (point_on_segment(start, side_start, side_end) <=
                  kCoincidentEdgeToleranceM &&
              point_on_segment(end, side_start, side_end) <=
                  kCoincidentEdgeToleranceM) {
            local_silhouette_edges.insert(index);
            break;
          }
        }
      }
    }

    std::vector<std::vector<LineVisibilitySpan>> visibility_spans(
        bucket->source_lines.size());
    std::vector<bool> fully_hidden_active_edge(bucket->source_lines.size(),
                                               false);
    std::vector<std::size_t> fully_hidden_active_indices;
    FaceOccluder occluder(edges_are_visible
                              ? std::span<const FaceTessellation>{}
                              : std::span<const FaceTessellation>(view_faces),
                          placement.model_to_view);
    for (std::size_t source_index = 0u;
         source_index < bucket->source_lines.size(); ++source_index) {
      const Line3D &source = bucket->source_lines[source_index];
      const bool cached_hidden = is_cached_hidden(source);
      visibility_spans[source_index] = {{0.0, 1.0, cached_hidden}};
      if (!view_faces.empty() && !edges_are_visible &&
          !(source.source_record_type == 0x31u &&
            !silhouette_occluders.empty())) {
        visibility_spans[source_index] = occluder.Split(source);
      } else if (view_faces.empty() && !bucket->has_legacy_records &&
                 (source.source_record_type == 0x21u ||
                  source.source_record_type == 0x23u)) {
        visibility_spans[source_index] = split_by_filling_models(source);
      }
      fully_hidden_active_edge[source_index] =
          (source.source_record_type == 0x21u ||
           source.source_record_type == 0x23u) &&
          visibility_spans[source_index].size() == 1u &&
          visibility_spans[source_index].front().hidden;
      if (fully_hidden_active_edge[source_index])
        fully_hidden_active_indices.push_back(source_index);
    }

    // A thin member often contributes two almost coincident projected edges.
    // When one edge lies exactly on a face boundary, the triangle clip can
    // leave it visible even though the parallel edge immediately behind it is
    // fully occluded. SolidWorks resolves both as hidden. Limit that inference
    // to short topology fragments in an orthographic view; closed-body
    // contours and their local silhouettes keep their independent visibility.
    const auto has_hidden_parallel_companion = [&](std::size_t source_index) {
      if (largest_direction_component < 0.999 ||
          connected_edges[find_parent(source_index)].size() >= 8u) {
        return false;
      }
      const Line3D &source = bucket->source_lines[source_index];
      if ((source.source_record_type != 0x21u &&
           source.source_record_type != 0x23u) ||
          fully_hidden_active_edge[source_index]) {
        return false;
      }
      const Vec2 source_start = project(source.start);
      const Vec2 source_end = project(source.end);
      const double source_dx = source_end.x - source_start.x;
      const double source_dy = source_end.y - source_start.y;
      const double source_length = std::hypot(source_dx, source_dy);
      constexpr double kMinimumPairedEdgeLengthM = 0.005;
      constexpr double kPairedEdgeEndpointToleranceM = 1e-7;
      constexpr double kPairedEdgeSeparationM = 0.0002;
      constexpr double kMaximumPairedEdgeDepthM = 0.01;
      if (source_length < kMinimumPairedEdgeLengthM)
        return false;
      const double tangent_x = source_dx / source_length;
      const double tangent_y = source_dy / source_length;
      for (const std::size_t candidate_index : fully_hidden_active_indices) {
        const Line3D &candidate = bucket->source_lines[candidate_index];
        if (candidate.source_record_type != source.source_record_type)
          continue;
        Vec2 candidate_start = project(candidate.start);
        Vec2 candidate_end = project(candidate.end);
        double candidate_dx = candidate_end.x - candidate_start.x;
        double candidate_dy = candidate_end.y - candidate_start.y;
        if (source_dx * candidate_dx + source_dy * candidate_dy < 0.0) {
          std::swap(candidate_start, candidate_end);
          candidate_dx = -candidate_dx;
          candidate_dy = -candidate_dy;
        }
        const double candidate_length =
            std::hypot(candidate_dx, candidate_dy);
        if (std::abs(candidate_length - source_length) >
            kPairedEdgeEndpointToleranceM) {
          continue;
        }
        const Vec2 start_delta{candidate_start.x - source_start.x,
                               candidate_start.y - source_start.y};
        const Vec2 end_delta{candidate_end.x - source_end.x,
                             candidate_end.y - source_end.y};
        const double start_along =
            start_delta.x * tangent_x + start_delta.y * tangent_y;
        const double end_along =
            end_delta.x * tangent_x + end_delta.y * tangent_y;
        if (std::abs(start_along) > kPairedEdgeEndpointToleranceM ||
            std::abs(end_along) > kPairedEdgeEndpointToleranceM) {
          continue;
        }
        const double start_across =
            start_delta.x * -tangent_y + start_delta.y * tangent_x;
        const double end_across =
            end_delta.x * -tangent_y + end_delta.y * tangent_x;
        if (std::abs(start_across - end_across) <=
                kPairedEdgeEndpointToleranceM &&
            std::abs(start_across) > kPairedEdgeEndpointToleranceM &&
            std::abs(start_across) <= kPairedEdgeSeparationM &&
            std::abs(ColumnDot(placement.model_to_view, 2u, candidate.start) -
                     ColumnDot(placement.model_to_view, 2u, source.start)) <=
                kMaximumPairedEdgeDepthM &&
            std::abs(ColumnDot(placement.model_to_view, 2u, candidate.end) -
                     ColumnDot(placement.model_to_view, 2u, source.end)) <=
                kMaximumPairedEdgeDepthM) {
          return true;
        }
      }
      return false;
    };

    for (std::size_t source_index = 0u;
         source_index < bucket->source_lines.size(); ++source_index) {
      if (duplicate_tangent_edges.contains(source_index))
        continue;
      const Line3D &source = bucket->source_lines[source_index];
      const bool cached_hidden = is_cached_hidden(source);
      const std::vector<LineVisibilitySpan> &spans =
          visibility_spans[source_index];
      const bool shadowed_by_hidden_companion =
          has_hidden_parallel_companion(source_index);
      for (std::size_t span_index = 0u; span_index < spans.size();
           ++span_index) {
        const LineVisibilitySpan &span = spans[span_index];
        const bool complete_computed_occlusion =
            spans.size() == 1u && spans.front().hidden;
        const Vec2 projected_source_start = project(source.start);
        const Vec2 projected_source_end = project(source.end);
        constexpr double kMinimumLocalSilhouetteLengthM = 0.005;
        const bool substantial_local_silhouette =
            local_silhouette_edges.contains(source_index) &&
            std::hypot(projected_source_end.x - projected_source_start.x,
                       projected_source_end.y - projected_source_start.y) >=
                kMinimumLocalSilhouetteLengthM;
        const bool hidden =
            (cached_hidden &&
             display_mode != DrawingDisplayMode::kWireframe) ||
            (!edges_are_visible &&
             (shadowed_by_hidden_companion ||
              (span.hidden &&
               (remove_hidden_edges || !(complete_computed_occlusion &&
                                         substantial_local_silhouette)))));
        if (remove_hidden_edges && cached_hidden)
          continue;
        const auto interpolate = [&](double fraction) {
          return Vec3{
              source.start.x + (source.end.x - source.start.x) * fraction,
              source.start.y + (source.end.y - source.start.y) * fraction,
              source.start.z + (source.end.z - source.start.z) * fraction};
        };
        Vec2 start = project(interpolate(span.start_fraction));
        Vec2 end = project(interpolate(span.end_fraction));
        if (!ClipToView(placement, start, end))
          continue;
        if (std::hypot(end.x - start.x, end.y - start.y) <
            kMinimumVisibilitySpanM) {
          continue;
        }
        LineStyle style;
        if (hidden) {
          style.pattern = LinePattern::kHidden;
          style.source_line_weight = hidden_line_weight;
        } else if (tangent_edge_representatives.contains(source_index)) {
          style.pattern = LinePattern::kPhantom;
          style.source_line_weight = tangent_line_weight;
        } else if (source_index < hatch_only_lines) {
          style.source_line_weight = hatch_line_weight;
        } else {
          style.source_line_weight = visible_line_weight;
        }
        const bool from_body =
            hatch_only_lines != 0u && source_index >= hatch_only_lines;
        sheet.entities.emplace_back(
            Line2D{start, end, style,
                   (from_body ? "SectionBodies/"
                              : "Contents/VBLists/uiViewBucket_c/") +
                       placement.name +
                       "/offset=" + std::to_string(source.source_offset) +
                       "/record=" + std::to_string(source.source_record_type) +
                       "/span=" + std::to_string(span_index)});
      }
    }

    const auto point_segment_distance = [](Vec2 point, const Line2D &line) {
      const double dx = line.end.x - line.start.x;
      const double dy = line.end.y - line.start.y;
      const double length_squared = dx * dx + dy * dy;
      if (length_squared <= 1e-24)
        return std::hypot(point.x - line.start.x, point.y - line.start.y);
      const double fraction = std::clamp(
          ((point.x - line.start.x) * dx + (point.y - line.start.y) * dy) /
              length_squared,
          0.0, 1.0);
      return std::hypot(point.x - (line.start.x + fraction * dx),
                        point.y - (line.start.y + fraction * dy));
    };
    const auto computed_hidden = [](const Line2D &line) {
      return line.style.pattern == LinePattern::kHidden &&
             (line.source_table.find("/record=33/") != std::string::npos ||
              line.source_table.find("/record=35/") != std::string::npos);
    };

    // A line on the convex boundary of the complete projected cache is a
    // drawing silhouette. No face can correctly occlude it from outside the
    // view, even when ambiguous assembly ownership makes the depth test choose
    // a coincident face from another component.
    std::vector<Vec2> projected_points;
    for (auto iterator =
             sheet.entities.begin() +
             static_cast<std::ptrdiff_t>(view_entity_begin);
         iterator != sheet.entities.end(); ++iterator) {
      const Line2D *line = std::get_if<Line2D>(&*iterator);
      if (line == nullptr)
        continue;
      projected_points.push_back(line->start);
      projected_points.push_back(line->end);
    }
    std::sort(projected_points.begin(), projected_points.end(),
              [](Vec2 left, Vec2 right) {
                return left.x < right.x ||
                       (left.x == right.x && left.y < right.y);
              });
    projected_points.erase(
        std::unique(projected_points.begin(), projected_points.end(),
                    [](Vec2 left, Vec2 right) {
                      return left.x == right.x && left.y == right.y;
                    }),
        projected_points.end());
    const auto turn = [](Vec2 origin, Vec2 first, Vec2 second) {
      return (first.x - origin.x) * (second.y - origin.y) -
             (first.y - origin.y) * (second.x - origin.x);
    };
    std::vector<Vec2> projected_hull;
    if (projected_points.size() >= 3u) {
      projected_hull.reserve(projected_points.size() * 2u);
      for (const Vec2 point : projected_points) {
        while (projected_hull.size() >= 2u &&
               turn(projected_hull[projected_hull.size() - 2u],
                    projected_hull.back(), point) <= 0.0) {
          projected_hull.pop_back();
        }
        projected_hull.push_back(point);
      }
      const std::size_t lower_size = projected_hull.size();
      for (auto iterator = projected_points.rbegin() + 1u;
           iterator != projected_points.rend(); ++iterator) {
        while (projected_hull.size() > lower_size &&
               turn(projected_hull[projected_hull.size() - 2u],
                    projected_hull.back(), *iterator) <= 0.0) {
          projected_hull.pop_back();
        }
        projected_hull.push_back(*iterator);
      }
      projected_hull.pop_back();
    }
    const auto on_projected_hull = [&](const Line2D &line) {
      for (std::size_t index = 0u; index < projected_hull.size(); ++index) {
        const Line2D boundary{projected_hull[index],
                              projected_hull[(index + 1u) %
                                             projected_hull.size()],
                              {}, {}};
        if (point_segment_distance(line.start, boundary) <=
                kCoincidentEdgeToleranceM &&
            point_segment_distance(line.end, boundary) <=
                kCoincidentEdgeToleranceM) {
          return true;
        }
      }
      return false;
    };
    for (auto iterator =
             sheet.entities.begin() +
             static_cast<std::ptrdiff_t>(view_entity_begin);
         iterator != sheet.entities.end(); ++iterator) {
      Line2D *line = std::get_if<Line2D>(&*iterator);
      if (line != nullptr && computed_hidden(*line) &&
          on_projected_hull(*line)) {
        line->style.pattern = LinePattern::kSolid;
        line->style.source_line_weight = visible_line_weight;
      }
    }

    // Assembly caches can also repeat a projected contour for two component
    // instances with sub-millimetre coordinate drift. SolidWorks resolves the
    // overlap in favour of the visible contour.
    constexpr double kOutlineOverlapToleranceM = 0.0002;
    constexpr double kParallelDirectionTolerance = 0.005;
    std::vector<Line2D> visible_outlines;
    for (auto iterator =
             sheet.entities.begin() +
             static_cast<std::ptrdiff_t>(view_entity_begin);
         iterator != sheet.entities.end(); ++iterator) {
      const Line2D *line = std::get_if<Line2D>(&*iterator);
      if (line != nullptr && line->style.pattern == LinePattern::kSolid)
        visible_outlines.push_back(*line);
    }
    const auto projected_outline_duplicate = [&](const Line2D &hidden) {
      const double hidden_dx = hidden.end.x - hidden.start.x;
      const double hidden_dy = hidden.end.y - hidden.start.y;
      const double hidden_length = std::hypot(hidden_dx, hidden_dy);
      if (hidden_length <= kMinimumVisibilitySpanM)
        return false;
      for (const Line2D &visible : visible_outlines) {
        const double visible_dx = visible.end.x - visible.start.x;
        const double visible_dy = visible.end.y - visible.start.y;
        const double visible_length = std::hypot(visible_dx, visible_dy);
        if (visible_length <= kMinimumVisibilitySpanM ||
            std::abs(hidden_dx * visible_dy - hidden_dy * visible_dx) >
                kParallelDirectionTolerance * hidden_length * visible_length) {
          continue;
        }
        if (point_segment_distance(hidden.start, visible) <=
                kOutlineOverlapToleranceM &&
            point_segment_distance(hidden.end, visible) <=
                kOutlineOverlapToleranceM) {
          return true;
        }
      }
      return false;
    };
    auto erase_begin = sheet.entities.begin() +
                       static_cast<std::ptrdiff_t>(view_entity_begin);
    sheet.entities.erase(
        std::remove_if(erase_begin, sheet.entities.end(),
                       [&](const DrawingEntity &entity) {
                         const Line2D *line = std::get_if<Line2D>(&entity);
                         if (line == nullptr)
                           return false;
                         if (remove_hidden_edges)
                           return line->style.pattern == LinePattern::kHidden;
                         return computed_hidden(*line) &&
                                projected_outline_duplicate(*line);
                       }),
        sheet.entities.end());
    if (sheet.entities.size() == view_entity_begin)
      sheet.views_without_edges.push_back(placement.name);
  }
  std::move(section_hatch_lines.begin(), section_hatch_lines.end(),
            std::back_inserter(sheet.entities));
  // KeyWords also lists the model views that the drawing uses. Drawing views
  // have the name of the placed ones, apart from the number.
  for (const std::string &name : keyword_views->selected) {
    const std::string_view stem = ViewNameStem(name);
    const auto has = [&](const auto &predicate) {
      return std::any_of(placements.begin(), placements.end(), predicate);
    };
    if (!stem.empty() && has([&](const DrawingViewPlacement &item) {
          return ViewNameStem(item.name) == stem;
        }) &&
        !has([&](const DrawingViewPlacement &item) {
          return item.name == name;
        }))
      sheet.views_without_edges.push_back(name);
  }

  // The cached text on hidden layers.
  std::vector<TextAnnotation> hidden_text;
  if (!display_lists.empty()) {
    const std::vector<uint32_t> hidden_layers = ReadHiddenLayers(definition);
    const auto cached_begin =
        static_cast<std::ptrdiff_t>(sheet.entities.size());
    auto display_lines = ReadDisplayListLines(
        display_lists, all_names, keyword_views->selected, sheet.width_m,
        sheet.height_m, display_object_ids, keyword_views->sheet_names,
        keyword_views->sheet_name, hidden_layers);
    if (display_lines.ok()) {
      std::vector<Line2D> parsed_lines = std::move(display_lines).value();
      for (FilledTriangle2D &triangle :
           FindDisplayListArrowheads(parsed_lines)) {
        const std::string_view object_id =
            DisplayObjectId(triangle.source_table);
        if (!object_id.empty()) {
          display_arrowhead_object_ids.emplace(object_id);
        }
        sheet.entities.emplace_back(std::move(triangle));
      }
      for (Line2D &line : parsed_lines) {
        sheet.entities.emplace_back(std::move(line));
      }
    }
    auto display_triangles = ReadDisplayListTriangles(
        display_lists, all_names, keyword_views->selected, sheet.width_m,
        sheet.height_m, display_object_ids, keyword_views->sheet_names,
        keyword_views->sheet_name, hidden_layers);
    if (display_triangles.ok()) {
      for (FilledTriangle2D &triangle : std::move(display_triangles).value())
        sheet.entities.emplace_back(std::move(triangle));
    }
    auto display_arcs = ReadDisplayListArcs(
        display_lists, all_names, keyword_views->selected, sheet.width_m,
        sheet.height_m, display_object_ids, keyword_views->sheet_names,
        keyword_views->sheet_name, hidden_layers);
    if (display_arcs.ok()) {
      for (Arc2D &arc : std::move(display_arcs).value()) {
        sheet.entities.emplace_back(std::move(arc));
      }
    }
    auto display_symbols = ReadDisplayListSymbols(
        display_lists, all_names, keyword_views->selected, sheet.width_m,
        sheet.height_m, display_object_ids, keyword_views->sheet_names,
        keyword_views->sheet_name, hidden_layers);
    if (display_symbols.ok()) {
      DisplaySymbols symbols = std::move(display_symbols).value();
      for (Line2D &line : symbols.lines)
        sheet.entities.emplace_back(std::move(line));
      for (Arc2D &arc : symbols.arcs)
        sheet.entities.emplace_back(std::move(arc));
      sheet.unknown_symbols = std::move(symbols.unknown);
    }
    // The cache contains the outline of a detail only in the view that it
    // belongs to. The style is the same in the detail view.
    std::vector<DrawingEntity> detail_outlines;
    for (const OutlinedView &detail : drawn_outlined_views) {
      const std::span<const DrawingEntity> cached(
          sheet.entities.begin() + cached_begin, sheet.entities.end());
      for (const DrawingViewPlacement &parent : placements) {
        if (parent.name == detail.placement.name ||
            parent.model_to_view != detail.placement.model_to_view)
          continue;
        const auto style =
            internal::FindOutlineStyle(cached, detail.placement, parent);
        if (!style)
          continue;
        const auto document = keyword_views->documents.find(parent.name);
        std::vector<FaceTessellation> faces =
            FacesFillingView(parent, face_tessellations, components,
                             document != keyword_views->documents.end()
                                 ? std::string_view(document->second)
                                 : std::string_view());
        const auto pieces = internal::DrawOutline(
            detail.placement, faces.empty() ? detail.faces : faces, *style);
        detail_outlines.insert(detail_outlines.end(), pieces.begin(),
                               pieces.end());
        break;
      }
    }
    sheet.entities.insert(sheet.entities.end(), detail_outlines.begin(),
                          detail_outlines.end());
    // The fills belong below the lines.
    if (const auto fills = internal::ReadAreaFills(definition);
        !fills.empty()) {
      std::vector<Line2D> lines;
      std::vector<Arc2D> arcs;
      for (auto entity = sheet.entities.begin() + cached_begin;
           entity != sheet.entities.end(); ++entity) {
        if (const auto *line = std::get_if<Line2D>(&*entity))
          lines.push_back(*line);
        else if (const auto *arc = std::get_if<Arc2D>(&*entity))
          arcs.push_back(*arc);
      }
      std::vector<internal::BlockPlacement> blocks =
          internal::ReadBlockPlacements(definition);
      // The sketch of the sheet itself has the coordinates of the sheet.
      std::erase_if(blocks, [](const internal::BlockPlacement &placement) {
        return placement.cosine == 1.0 && placement.scale == 1.0 &&
               placement.translation.x == 0.0 && placement.translation.y == 0.0;
      });
      blocks.insert(blocks.begin(), internal::BlockPlacement{});
      auto regions = internal::PlaceAreaFills(fills, blocks, lines, arcs);
      sheet.entities.insert(sheet.entities.begin() + cached_begin,
                            std::make_move_iterator(regions.begin()),
                            std::make_move_iterator(regions.end()));
    }
    auto parsed_text = ReadDisplayListText(
        display_lists, all_names, keyword_views->selected, sheet.width_m,
        sheet.height_m, display_object_ids, keyword_views->sheet_names,
        keyword_views->sheet_name, hidden_layers);
    if (parsed_text.ok())
      display_text = std::move(parsed_text).value();
    if (!hidden_layers.empty()) {
      auto all_text = ReadDisplayListText(
          display_lists, all_names, keyword_views->selected, sheet.width_m,
          sheet.height_m, display_object_ids, keyword_views->sheet_names,
          keyword_views->sheet_name);
      if (all_text.ok())
        hidden_text = std::move(all_text).value();
      std::erase_if(hidden_text, [&](const TextAnnotation &annotation) {
        return std::any_of(display_text.begin(), display_text.end(),
                           [&](const TextAnnotation &visible) {
                             return visible.text == annotation.text &&
                                    visible.origin.x == annotation.origin.x &&
                                    visible.origin.y == annotation.origin.y;
                           });
      });
    }
  }
  auto format_lines = ReadSheetFormatLines(
      definition, keyword_views->sheet_names, keyword_views->sheet_name,
      sheet.width_m, sheet.height_m,
      std::any_of(sheet.entities.begin(), sheet.entities.end(),
                  [](const DrawingEntity &entity) {
                    return std::holds_alternative<RasterImage2D>(entity);
                  }));
  if (format_lines.ok()) {
    std::vector<Line2D> parsed_lines = std::move(format_lines).value();
    for (Line2D &line : parsed_lines) {
      const auto same_point = [](Vec2 left, Vec2 right) {
        return std::abs(left.x - right.x) < 1e-10 &&
               std::abs(left.y - right.y) < 1e-10;
      };
      const bool duplicate =
          std::any_of(sheet.entities.begin(), sheet.entities.end(),
                      [&](const auto &entity) {
                        const Line2D *existing = std::get_if<Line2D>(&entity);
                        return existing != nullptr &&
                               ((same_point(existing->start, line.start) &&
                                 same_point(existing->end, line.end)) ||
                                (same_point(existing->start, line.end) &&
                                 same_point(existing->end, line.start)));
                      });
      if (duplicate)
        continue;
      sheet.entities.emplace_back(std::move(line));
    }
  }

  auto format_text = ReadSheetFormatText(definition, keyword_views->sheet_names,
                                         keyword_views->sheet_name);
  if (format_text.ok()) {
    std::vector<TextAnnotation> parsed_text = std::move(format_text).value();
    for (TextAnnotation &annotation : parsed_text) {
      const auto is_same = [&](const TextAnnotation &candidate) {
        return candidate.text == annotation.text &&
               std::hypot(candidate.origin.x - annotation.origin.x,
                          candidate.origin.y - annotation.origin.y) < 1e-7 &&
               std::abs(std::remainder(candidate.rotation_radians -
                                           annotation.rotation_radians,
                                       2.0 * std::acos(-1.0))) < 1e-8;
      };
      const bool cached =
          std::any_of(display_text.begin(), display_text.end(), is_same) ||
          std::any_of(hidden_text.begin(), hidden_text.end(), is_same);
      if (cached)
        continue;
      sheet.entities.emplace_back(std::move(annotation));
    }
  }

  auto weldment_lines = ReadLegacyWeldmentTableLines(
      definition, keyword_views->sheet_names, keyword_views->sheet_name);
  if (weldment_lines.ok()) {
    std::vector<Line2D> parsed_lines = std::move(weldment_lines).value();
    for (Line2D &line : parsed_lines) {
      sheet.entities.emplace_back(std::move(line));
    }
  }
  auto weldment_text = ReadLegacyWeldmentTableText(
      definition, keyword_views->sheet_names, keyword_views->sheet_name);
  if (weldment_text.ok()) {
    std::vector<TextAnnotation> parsed_text = std::move(weldment_text).value();
    const std::size_t cached_matches = static_cast<std::size_t>(std::count_if(
        parsed_text.begin(), parsed_text.end(),
        [&](const TextAnnotation &annotation) {
          return std::any_of(
              display_text.begin(), display_text.end(),
              [&](const TextAnnotation &candidate) {
                return candidate.text == annotation.text &&
                       std::hypot(candidate.origin.x - annotation.origin.x,
                                  candidate.origin.y - annotation.origin.y) <
                           0.006;
              });
        }));
    // Three matching cells establish that DisplayLists contains the complete
    // cached table, whose baselines and text styles are more faithful than the
    // reconstructed Definition cells. The cache does not always repeat a
    // usable font-height record, so retain its exact origins but transfer the
    // validated per-cell height from Definition. Also discard the reconstructed
    // grid: its inferred row origin can differ from the cached grid by about a
    // millimetre and would otherwise create doubled horizontal rules.
    if (cached_matches < 3u) {
      for (TextAnnotation &annotation : parsed_text) {
        sheet.entities.emplace_back(std::move(annotation));
      }
    } else {
      for (TextAnnotation &cached : display_text) {
        const TextAnnotation *closest = nullptr;
        double closest_distance = 0.006;
        for (const TextAnnotation &reconstructed : parsed_text) {
          if (cached.text != reconstructed.text)
            continue;
          const double distance =
              std::hypot(cached.origin.x - reconstructed.origin.x,
                         cached.origin.y - reconstructed.origin.y);
          if (distance < closest_distance) {
            closest = &reconstructed;
            closest_distance = distance;
          }
        }
        if (closest != nullptr)
          cached.height = closest->height;
      }
      std::erase_if(sheet.entities, [](const DrawingEntity &entity) {
        const Line2D *line = std::get_if<Line2D>(&entity);
        return line != nullptr &&
               line->source_table ==
                   "Contents/Definition/moDisplayWeldmentTable_c/grid";
      });
    }
  }

  if (!tables.empty()) {
    auto table_geometry = ReadTablesXml(tables);
    if (table_geometry.ok()) {
      const auto source = std::find_if(
          table_geometry.value().sheets.begin(),
          table_geometry.value().sheets.end(),
          [&](const auto &item) { return item.name == sheet.name; });
      if (source != table_geometry.value().sheets.end()) {
        sheet.entities.insert(sheet.entities.end(), source->entities.begin(),
                              source->entities.end());
      }
    }
  }

  auto dimensions = ReadLegacyDimensions(definition, keyword_views->sheet_names,
                                         keyword_views->sheet_name);
  if (dimensions.ok()) {
    std::vector<const DrawingViewPlacement *> selected_placements;
    for (const DrawingViewPlacement &placement : placements) {
      if (selected.contains(placement.name)) {
        selected_placements.push_back(&placement);
      }
    }
    // The legacy record does not yet expose its owning view reference. A
    // single-view sheet is unambiguous; retain text-only dimensions on more
    // complex sheets until that relationship is decoded.
    const double paper_scale = selected_placements.size() == 1u
                                   ? selected_placements.front()->scale
                                   : 0.0;
    std::vector<Dimension> parsed_dimensions = std::move(dimensions).value();
    for (Dimension &dimension : parsed_dimensions) {
      dimension.paper_length_m = dimension.measured_value_m * paper_scale;
      sheet.entities.emplace_back(std::move(dimension));
    }
  }
  auto balloons = ReadLegacyBomBalloons(definition, keyword_views->sheet_names,
                                        keyword_views->sheet_name);
  std::vector<BomBalloon> parsed_balloons;
  if (balloons.ok()) {
    parsed_balloons = std::move(balloons).value();
  }
  // The Definition does not tell that a balloon is on a hidden layer. Its
  // leader does not have a layer in the cache, but ends at the known anchor.
  std::vector<Vec2> hidden_anchors;
  std::erase_if(parsed_balloons, [&](const BomBalloon &balloon) {
    const auto is_label = [&](const TextAnnotation &text) {
      return text.text == balloon.text &&
             std::hypot(text.origin.x - balloon.text_origin.x,
                        text.origin.y - balloon.text_origin.y) <
                 kDisplayListBalloonLabelToleranceM;
    };
    const bool hidden =
        std::any_of(hidden_text.begin(), hidden_text.end(), is_label) &&
        std::none_of(display_text.begin(), display_text.end(), is_label);
    if (hidden)
      hidden_anchors.push_back(balloon.leader_anchor);
    return hidden;
  });
  if (!hidden_anchors.empty()) {
    const auto is_anchor = [&](Vec2 point) {
      return std::any_of(
          hidden_anchors.begin(), hidden_anchors.end(), [&](Vec2 anchor) {
            return std::hypot(point.x - anchor.x, point.y - anchor.y) < 1e-7;
          });
    };
    std::erase_if(sheet.entities, [&](const DrawingEntity &entity) {
      const auto cached = [](std::string_view source) {
        return source.starts_with("Contents/DisplayLists/");
      };
      if (const auto *line = std::get_if<Line2D>(&entity))
        return cached(line->source_table) &&
               (is_anchor(line->start) || is_anchor(line->end));
      const auto *triangle = std::get_if<FilledTriangle2D>(&entity);
      return triangle != nullptr && cached(triangle->source_table) &&
             std::any_of(triangle->points.begin(), triangle->points.end(),
                         is_anchor);
    });
  }
  // The richer Definition record gives us the balloon label and arrow anchor,
  // while DisplayLists often already carries the exact bent leader.  Mark a
  // matching cached segment so SvgWriter does not draw a second straight
  // leader over it.  Keep the other endpoint to orient the arrowhead along the
  // native final segment.
  for (BomBalloon &balloon : parsed_balloons) {
    constexpr double kLeaderEndpointToleranceM = 1e-7;
    const auto same_point = [&](Vec2 point) {
      return std::hypot(point.x - balloon.leader_anchor.x,
                        point.y - balloon.leader_anchor.y) <
             kLeaderEndpointToleranceM;
    };
    for (const DrawingEntity &entity : sheet.entities) {
      const Line2D *line = std::get_if<Line2D>(&entity);
      if (line == nullptr ||
          !line->source_table.starts_with("Contents/DisplayLists/line/")) {
        continue;
      }
      if (same_point(line->start)) {
        balloon.has_cached_leader = true;
        balloon.cached_leader_point = line->end;
        break;
      }
      if (same_point(line->end)) {
        balloon.has_cached_leader = true;
        balloon.cached_leader_point = line->start;
        break;
      }
    }
  }
  // The cache has each visible label together with its leader. Without a line
  // at the anchor, the Definition record is something else, for example a
  // revision symbol without a leader or a cell of a table.
  if (!display_text.empty()) {
    std::erase_if(parsed_balloons, [](const BomBalloon &balloon) {
      return !balloon.has_cached_leader;
    });
  }
  // Prefer a complete native balloon (label, frame and leader under one
  // object ID). Definition's note origin is a layout point, not the cached
  // glyph baseline; reconstructing it displaces the number outside its frame.
  std::set<std::string> native_balloon_ids;
  std::erase_if(parsed_balloons, [&](const BomBalloon &balloon) {
    for (const TextAnnotation &text : display_text) {
      if (text.text != balloon.text ||
          std::hypot(text.origin.x - balloon.text_origin.x,
                     text.origin.y - balloon.text_origin.y) >=
              kDisplayListBalloonLabelToleranceM)
        continue;
      const std::string id(DisplayObjectId(text.source_table));
      // Without an object ID, the label is still the one of the leader.
      if (id.empty())
        return true;
      const bool frame = std::any_of(
          sheet.entities.begin(), sheet.entities.end(), [&](const auto &e) {
            const auto *arc = std::get_if<Arc2D>(&e);
            return arc && DisplayObjectId(arc->source_table) == id;
          });
      const bool leader = std::any_of(
          sheet.entities.begin(), sheet.entities.end(), [&](const auto &e) {
            const auto *line = std::get_if<Line2D>(&e);
            return line && DisplayObjectId(line->source_table) == id &&
                   (std::hypot(line->start.x - balloon.leader_anchor.x,
                               line->start.y - balloon.leader_anchor.y) <
                        1e-7 ||
                    std::hypot(line->end.x - balloon.leader_anchor.x,
                               line->end.y - balloon.leader_anchor.y) < 1e-7);
          });
      if (frame && leader) {
        native_balloon_ids.insert(id);
        return true;
      }
    }
    return false;
  });
  // DisplayLists repeats text already represented by the richer legacy BOM
  // balloon entity. Match both label and nearby centre so ordinary dimensions
  // containing the same number are retained.
  std::erase_if(display_text, [&](const TextAnnotation &annotation) {
    return std::any_of(
        parsed_balloons.begin(), parsed_balloons.end(),
        [&](const BomBalloon &balloon) {
          return annotation.text == balloon.text &&
                 std::hypot(annotation.origin.x - balloon.text_origin.x,
                            annotation.origin.y - balloon.text_origin.y) <
                     kDisplayListBalloonLabelToleranceM;
        });
  });
  // The cache repeats table cells, but with the style of each cell.
  std::erase_if(sheet.entities, [&](const DrawingEntity &entity) {
    const auto *cell = std::get_if<TextAnnotation>(&entity);
    return cell != nullptr && !cell->height_is_cap_height &&
           std::any_of(display_text.begin(), display_text.end(),
                       [&](const TextAnnotation &cached) {
                         return SameText(*cell, cached);
                       });
  });
  for (TextAnnotation &annotation : display_text) {
    // A cached dimension owns a pair of arrowheads under the same DisplayLists
    // objID as its text. BOM balloons have only one arrowhead and therefore
    // keep their drawing/template font. This also covers linear dimensions,
    // which do not have the circular arc used by angular dimensions.
    const std::string_view object_id = DisplayObjectId(annotation.source_table);
    if (!native_balloon_ids.contains(std::string(object_id)) &&
        !object_id.empty() &&
        display_arrowhead_object_ids.count(std::string(object_id)) >= 2u) {
      annotation.font_family = "osifont";
    }
    const bool duplicate = std::any_of(
        sheet.entities.begin(), sheet.entities.end(),
        [&](const DrawingEntity &entity) {
          const TextAnnotation *existing = std::get_if<TextAnnotation>(&entity);
          return existing != nullptr && SameText(*existing, annotation);
        });
    if (duplicate)
      continue;
    sheet.entities.emplace_back(std::move(annotation));
  }
  for (BomBalloon &balloon : parsed_balloons) {
    sheet.entities.emplace_back(std::move(balloon));
  }
  for (DrawingEntity &entity : sheet.entities) {
    if (auto *text = std::get_if<TextAnnotation>(&entity))
      MoveOriginToBaseline(*text);
  }
  if (sheet.entities.empty()) {
    return Result<DrawingSheetGeometry>::Err(
        "No cached view or table geometry found for requested sheet");
  }
  return Result<DrawingSheetGeometry>::Ok(std::move(sheet));
}

} // namespace openswx
