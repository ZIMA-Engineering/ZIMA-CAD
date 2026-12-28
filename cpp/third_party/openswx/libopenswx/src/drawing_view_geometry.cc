// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/drawing_geometry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string_view>

namespace openswx {
namespace {

constexpr std::array<uint8_t, 4> kClassMarker = {0xFF, 0xFF, 0x01, 0x00};
constexpr std::array<uint8_t, 2> kRepeatedClassToken = {0x01, 0x80};
constexpr std::array<uint8_t, 3> kCachedPolylineMarkerSuffix = {0x03, 0x00,
                                                                0x00};
constexpr std::string_view kViewBucketClass = "uiViewBucket_c";
constexpr uint32_t kMaximumCachedPolylinePoints = 256u;

bool IsHiddenCachedSegment(uint8_t record_type) {
  return record_type == 0x31u || record_type == 0x33u;
}

uint16_t ReadU16Le(std::span<const uint8_t> data, std::size_t offset) {
  return static_cast<uint16_t>(data[offset]) |
         static_cast<uint16_t>(static_cast<uint16_t>(data[offset + 1]) << 8u);
}

uint32_t ReadU32Le(std::span<const uint8_t> data, std::size_t offset) {
  return static_cast<uint32_t>(data[offset]) |
         (static_cast<uint32_t>(data[offset + 1u]) << 8u) |
         (static_cast<uint32_t>(data[offset + 2u]) << 16u) |
         (static_cast<uint32_t>(data[offset + 3u]) << 24u);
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
  float value = 0.0f;
  std::memcpy(&value, bytes.data(), sizeof(value));
  return value;
}

// One edge of a uiViewBucket_c written by SolidWorks 2009-2023:
//   u32 component, u32 tangent (0/1), u32 point_count,
//   point_count * 3 float32 (up to SW 2017) or float64 (later),
//   u8 0, u32 curve_type (0 line, 1 circle, 2 ellipse), u32 value_count,
//   value_count float64 describing the exact curve, then u32 if there are any,
//   u32 style, u32 0, u32 0xFFFFFFFF.
struct LegacyPolyline {
  std::size_t points = 0;  // offset of the first coordinate
  std::size_t end = 0;
  uint32_t count = 0;
  bool tangent = false;
};

std::optional<LegacyPolyline>
ReadLegacyPolyline(std::span<const uint8_t> data, std::size_t offset,
                   std::size_t limit, bool float32) {
  constexpr std::size_t kHeaderBytes = 12u;
  constexpr std::size_t kCurveHeaderBytes = 9u;
  constexpr std::size_t kTrailerBytes = 12u;
  constexpr uint32_t kMaximumComponent = 0xFFFFu;
  constexpr uint32_t kMaximumCurveType = 0xFFu;
  constexpr uint32_t kMaximumCurveValues = 4096u;
  if (limit > data.size() || offset > limit || limit - offset < kHeaderBytes)
    return std::nullopt;
  const uint32_t tangent = ReadU32Le(data, offset + 4u);
  if (ReadU32Le(data, offset) > kMaximumComponent || tangent > 1u)
    return std::nullopt;
  LegacyPolyline record;
  record.tangent = tangent == 1u;
  record.count = ReadU32Le(data, offset + 8u);
  record.points = offset + kHeaderBytes;
  const std::size_t coordinate_bytes = float32 ? sizeof(float) : sizeof(double);
  if (record.count < 2u ||
      record.count > (limit - record.points) / (3u * coordinate_bytes))
    return std::nullopt;
  const std::size_t coordinates = static_cast<std::size_t>(record.count) * 3u;
  const std::size_t curve = record.points + coordinates * coordinate_bytes;
  if (limit - curve < kCurveHeaderBytes || data[curve] != 0u)
    return std::nullopt;
  const uint32_t curve_type = ReadU32Le(data, curve + 1u);
  const uint32_t value_count = ReadU32Le(data, curve + 5u);
  if (curve_type > kMaximumCurveType || value_count > kMaximumCurveValues)
    return std::nullopt;
  const std::size_t trailer =
      curve + kCurveHeaderBytes +
      (value_count == 0u ? 0u : value_count * sizeof(double) + 4u);
  if (trailer > limit || limit - trailer < kTrailerBytes ||
      ReadU32Le(data, trailer + 4u) != 0u ||
      ReadU32Le(data, trailer + 8u) != 0xFFFFFFFFu)
    return std::nullopt;
  record.end = trailer + kTrailerBytes;
  for (std::size_t index = 0; index < coordinates; ++index) {
    const std::size_t at = record.points + index * coordinate_bytes;
    const double value =
        float32 ? static_cast<double>(ReadF32Le(data, at)) : ReadF64Le(data, at);
    if (!std::isfinite(value) || std::abs(value) > 1.0e6)
      return std::nullopt;
  }
  return record;
}

std::vector<LegacyPolyline>
ReadLegacyPolylines(std::span<const uint8_t> data, std::size_t start,
                    std::size_t end, bool float32) {
  std::vector<LegacyPolyline> records;
  for (std::size_t offset = start; offset < end;) {
    auto record = ReadLegacyPolyline(data, offset, end, float32);
    // The bytes before a header can look like the header of a record with one
    // more point. Its first point is the real header then.
    while (record && float32) {
      const auto inner = ReadLegacyPolyline(data, record->points, end, true);
      if (!inner || inner->end != record->end)
        break;
      record = inner;
    }
    if (record)
      records.push_back(*record);
    offset = record ? record->end : offset + 1u;
  }
  return records;
}

// What follows the records differs between the versions.
struct LegacyTrailer {
  /// Whether the coordinates of the records are float32.
  bool float32 = false;
  /// Bytes between the record and the part that depends on flags.
  std::size_t fixed_bytes = 0u;
  /// Whether a flag tells if a bounding box follows, and the bytes of the box.
  std::size_t box_bytes = 0u;
  /// Bytes after the box, or whether another flag tells if 8 bytes follow.
  std::size_t end_bytes = 0u;
  bool has_end_flag = false;
};

constexpr std::array<LegacyTrailer, 6> kLegacyTrailers = {{
    {true, 4u, 0u, 0u, false},     // SolidWorks 2008
    {true, 8u, 0u, 0u, false},     // SolidWorks 2010
    {true, 28u, 0u, 0u, false},    // SolidWorks 2012
    {false, 32u, 100u, 0u, true},  // SolidWorks 2013
    {false, 28u, 82u, 36u, false}, // SolidWorks 2014
    {false, 28u, 83u, 36u, false}, // SolidWorks 2016
}};

/// The end of the trailer at the offset.
std::optional<std::size_t> SkipLegacyTrailer(std::span<const uint8_t> data,
                                             std::size_t offset,
                                             std::size_t limit,
                                             const LegacyTrailer &trailer) {
  const auto read_flag = [&]() -> std::optional<bool> {
    if (offset > limit || limit - offset < 4u || ReadU32Le(data, offset) > 1u)
      return std::nullopt;
    offset += 4u;
    return ReadU32Le(data, offset - 4u) == 1u;
  };
  offset += trailer.fixed_bytes;
  if (trailer.box_bytes != 0u) {
    const auto has_box = read_flag();
    if (!has_box)
      return std::nullopt;
    offset += *has_box ? trailer.box_bytes : 0u;
  }
  if (trailer.has_end_flag) {
    const auto has_end = read_flag();
    if (!has_end)
      return std::nullopt;
    offset += *has_end ? 8u : 0u;
  }
  offset += trailer.end_bytes;
  return offset > limit ? std::nullopt : std::optional(offset);
}

/// The edges at the start of a legacy bucket are in these lists. Each one is a
/// u32 count, then per edge a u32 number, the record and its trailer.
enum LegacyList : std::size_t {
  kVisibleSilhouettes,
  kHiddenSilhouettes,
  kVisibleEdges,
  kHiddenEdges,
  kHatch,
  kLegacyListCount,
};

/// The list of each record by the offset of its first coordinate. Empty if the
/// lists cannot be read without a gap.
std::map<std::size_t, LegacyList>
ReadLegacyLists(std::span<const uint8_t> data, std::size_t start,
                std::size_t end, const LegacyTrailer &trailer) {
  std::map<std::size_t, LegacyList> lists;
  std::size_t offset = start;
  for (std::size_t list = 0u; list < kLegacyListCount; ++list) {
    if (offset > end || end - offset < 4u)
      return {};
    const uint32_t count = ReadU32Le(data, offset);
    offset += 4u;
    for (uint32_t index = 0u; index < count; ++index) {
      const auto record =
          ReadLegacyPolyline(data, offset + 4u, end, trailer.float32);
      if (!record)
        return {};
      const auto next = SkipLegacyTrailer(data, record->end, end, trailer);
      if (!next)
        return {};
      lists.emplace(record->points, static_cast<LegacyList>(list));
      offset = *next;
    }
  }
  return lists;
}

/// The profile of a break-out on the faces that it cuts.
constexpr uint8_t kBreakOutType = 0x41u;

std::optional<uint32_t>
ReadCachedPolylinePointCount(std::span<const uint8_t> data,
                             std::size_t offset, std::size_t limit) {
  if (limit > data.size() || offset > limit || limit - offset < 8u ||
      !std::equal(kCachedPolylineMarkerSuffix.begin(),
                  kCachedPolylineMarkerSuffix.end(),
                  data.begin() + static_cast<std::ptrdiff_t>(offset + 1u))) {
    return std::nullopt;
  }
  const uint8_t record_type = data[offset];
  const bool known_type = record_type == 0x01u || record_type == 0x03u ||
                          record_type == 0x11u || record_type == 0x13u ||
                          record_type == 0x21u || record_type == 0x23u ||
                          record_type == 0x31u || record_type == 0x33u ||
                          record_type == kBreakOutType;
  if (!known_type)
    return std::nullopt;
  const uint32_t count = ReadU32Le(data, offset + 4u);
  if (count < 2u || count > kMaximumCachedPolylinePoints ||
      count > (limit - offset - 8u) / (3u * sizeof(double))) {
    return std::nullopt;
  }
  for (uint32_t index = 0; index < count * 3u; ++index) {
    const double value = ReadF64Le(data, offset + 8u + index * sizeof(double));
    if (!std::isfinite(value) || std::abs(value) > 1.0e6)
      return std::nullopt;
  }
  return count;
}

bool IsActiveCachedPolyline(uint8_t record_type) {
  // 0x2* records are active visible edges and 0x3* records are active hidden
  // edges. Their 0x0*/0x1* counterparts belong to the suppressed cache.
  return record_type == 0x21u || record_type == 0x23u ||
         record_type == 0x31u || record_type == 0x33u;
}

bool IsSuppressedCachedPolyline(uint8_t record_type) {
  return record_type == 0x01u || record_type == 0x03u ||
         record_type == 0x11u || record_type == 0x13u;
}

bool ValidBucketHeader(std::span<const uint8_t> data, std::size_t offset) {
  if (offset > data.size() || data.size() - offset < 42u)
    return false;
  const double x = ReadF64Le(data, offset);
  const double y = ReadF64Le(data, offset + 8u);
  const double z = ReadF64Le(data, offset + 16u);
  const double scale = ReadF64Le(data, offset + 32u);
  const double norm = x * x + y * y + z * z;
  return std::isfinite(norm) && std::abs(norm - 1.0) < 1e-8 &&
         std::isfinite(scale) && scale > 0.0 && scale < 1.0e6;
}

void AppendUtf8(std::string &output, uint32_t codepoint) {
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

std::vector<std::string> FindViewReferences(std::span<const uint8_t> data) {
  std::vector<std::string> references;
  for (std::size_t offset = 0; offset + 4u <= data.size(); ++offset) {
    if (data[offset] != 0xFFu || data[offset + 1u] != 0xFEu ||
        data[offset + 2u] != 0xFFu) {
      continue;
    }
    const std::size_t units = data[offset + 3u];
    const std::size_t start = offset + 4u;
    if (units == 0u || units == 255u || start > data.size() ||
        units > (data.size() - start) / 2u) {
      continue;
    }
    std::string value;
    value.reserve(units);
    bool valid = true;
    for (std::size_t index = 0; index < units; ++index) {
      const uint16_t codepoint = ReadU16Le(data, start + index * 2u);
      if (codepoint == 0u || (codepoint >= 0xD800u && codepoint <= 0xDFFFu)) {
        valid = false;
        break;
      }
      AppendUtf8(value, codepoint);
    }
    if (valid && value.find('@') != std::string::npos)
      references.push_back(std::move(value));
  }
  return references;
}

/// The first reference to a view or to a component of the top assembly.
std::optional<std::string>
FindViewReference(std::span<const std::string> references) {
  const auto found = std::find_if(
      references.begin(), references.end(), [](const std::string &value) {
        const auto separator = value.find('@');
        return separator > 0u && separator + 1u < value.size() &&
               value.find('@', separator + 1u) == std::string::npos &&
               value.find_first_of("/\\") == std::string::npos;
      });
  return found == references.end() ? std::nullopt : std::optional(*found);
}

Vec3 Cross(Vec3 left, Vec3 right) {
  return {left.y * right.z - left.z * right.y,
          left.z * right.x - left.x * right.z,
          left.x * right.y - left.y * right.x};
}

Vec3 Normalize(Vec3 value) {
  const double length =
      std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
  return {value.x / length, value.y / length, value.z / length};
}

double Dot(Vec3 left, Vec3 right) {
  return left.x * right.x + left.y * right.y + left.z * right.z;
}

Vec2 Project(Vec3 point, Vec3 horizontal, Vec3 vertical, double scale) {
  return {Dot(point, horizontal) / scale, Dot(point, vertical) / scale};
}

} // namespace

Result<std::vector<CachedDrawingView>>
DrawingGeometryReader::ReadViewBuckets(std::span<const uint8_t> data) {
  if (data.size() < 24u ||
      !std::equal(kClassMarker.begin(), kClassMarker.end(), data.begin() + 4)) {
    return Result<std::vector<CachedDrawingView>>::Err(
        "VBLists does not start with a class array");
  }
  const uint16_t class_length = ReadU16Le(data, 8u);
  if (class_length != kViewBucketClass.size() ||
      10u + class_length > data.size() ||
      !std::equal(kViewBucketClass.begin(), kViewBucketClass.end(),
                  data.begin() + 10)) {
    return Result<std::vector<CachedDrawingView>>::Err(
        "VBLists does not declare uiViewBucket_c first");
  }

  std::vector<std::size_t> starts = {10u + class_length};
  for (std::size_t offset = starts.front(); offset + 44u <= data.size();
       ++offset) {
    if (data[offset] == kRepeatedClassToken[0] &&
        data[offset + 1u] == kRepeatedClassToken[1] &&
        ValidBucketHeader(data, offset + 2u)) {
      starts.push_back(offset + 2u);
      ++offset;
    }
  }
  if (!ValidBucketHeader(data, starts.front())) {
    return Result<std::vector<CachedDrawingView>>::Err(
        "First uiViewBucket_c header is invalid");
  }

  std::size_t bucket_section_end = data.size();
  for (std::size_t offset = starts.back() + 42u;
       offset + kClassMarker.size() + 2u <= data.size(); ++offset) {
    if (!std::equal(kClassMarker.begin(), kClassMarker.end(),
                    data.begin() + static_cast<std::ptrdiff_t>(offset)))
      continue;
    const std::size_t length = ReadU16Le(data, offset + 4u);
    if (length == 0u || length > 256u || length > data.size() - offset - 6u)
      continue;
    const auto name = data.subspan(offset + 6u, length);
    if (!std::all_of(name.begin(), name.end(), [](uint8_t c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || c == '_';
        }))
      continue;
    bucket_section_end = offset;
    break;
  }

  std::vector<CachedDrawingView> views;
  views.reserve(starts.size());
  bool all_empty = true;
  for (std::size_t index = 0; index < starts.size(); ++index) {
    const std::size_t start = starts[index];
    const std::size_t end = index + 1u < starts.size() ? starts[index + 1u] - 2u
                                                       : bucket_section_end;
    if (end <= start + 42u) {
      all_empty = false;
      continue;
    }

    CachedDrawingView view;
    view.source_offset = start;
    view.direction = {ReadF64Le(data, start), ReadF64Le(data, start + 8u),
                      ReadF64Le(data, start + 16u)};
    view.scale_denominator = ReadF64Le(data, start + 32u);
    view.components = FindViewReferences(data.subspan(start, end - start));
    const auto reference = FindViewReference(view.components);
    if (reference) {
      const std::size_t separator = reference->find('@');
      view.referenced_document = reference->substr(0, separator);
      view.name = reference->substr(separator + 1u);
    } else {
      view.name = "view@" + std::to_string(start);
    }
    view.geometry.name = view.name;

    const Vec3 preferred_up = std::abs(view.direction.z) > 0.95
                                  ? Vec3{0.0, 1.0, 0.0}
                                  : Vec3{0.0, 0.0, 1.0};
    const Vec3 horizontal = Normalize(Cross(preferred_up, view.direction));
    const Vec3 vertical = Normalize(Cross(view.direction, horizontal));
    // Shared topological edges are serialized once per adjacent face. The
    // two copies can differ by sub-nanometre floating-point noise.
    constexpr double kDuplicateCoordinateToleranceM = 1e-8;
    std::set<std::array<int64_t, 6>> emitted_segments;
    std::set<std::array<int64_t, 6>> hatch_segments;
    const auto quantize = [](double value) {
      return static_cast<int64_t>(
          std::llround(value / kDuplicateCoordinateToleranceM));
    };
    const auto segment_key = [&](Vec3 first, Vec3 second) {
      std::array<int64_t, 3> first_key = {quantize(first.x), quantize(first.y),
                                          quantize(first.z)};
      std::array<int64_t, 3> second_key = {
          quantize(second.x), quantize(second.y), quantize(second.z)};
      if (second_key < first_key)
        std::swap(first_key, second_key);
      return std::array<int64_t, 6>{first_key[0],  first_key[1],
                                    first_key[2],  second_key[0],
                                    second_key[1], second_key[2]};
    };
    const auto emit_segment = [&](Vec3 first, Vec3 second, LineStyle style,
                                  std::size_t record_offset,
                                  uint8_t record_type) {
      if (emitted_segments.insert(segment_key(first, second)).second) {
        view.geometry.entities.emplace_back(Line2D{
            Project(first, horizontal, vertical, view.scale_denominator),
            Project(second, horizontal, vertical, view.scale_denominator),
            style, "Contents/VBLists/uiViewBucket_c"});
        view.source_lines.push_back(
            {first, second, static_cast<uint64_t>(record_offset), record_type});
      }
    };

    std::size_t modern_records = 0u;
    const auto cached_point = [&](std::size_t offset, uint32_t point_index) {
      const std::size_t coordinates =
          offset + 8u +
          static_cast<std::size_t>(point_index) * 3u * sizeof(double);
      return Vec3{ReadF64Le(data, coordinates),
                  ReadF64Le(data, coordinates + 8u),
                  ReadF64Le(data, coordinates + 16u)};
    };
    const auto emit_record = [&](std::size_t offset, uint32_t point_count,
                                 LineStyle style, uint8_t record_type) {
      Vec3 first = cached_point(offset, 0u);
      for (uint32_t point_index = 1u; point_index < point_count;
           ++point_index) {
        const Vec3 second = cached_point(offset, point_index);
        emit_segment(first, second, style, offset, record_type);
        first = second;
      }
    };
    const auto append_record = [&](std::vector<Line3D> &lines,
                                   std::size_t offset, uint32_t point_count,
                                   uint8_t record_type) {
      for (uint32_t point = 1u; point < point_count; ++point)
        lines.push_back({cached_point(offset, point - 1u),
                         cached_point(offset, point),
                         static_cast<uint64_t>(offset), record_type});
    };
    std::vector<std::pair<std::size_t, uint32_t>> suppressed_records;
    for (std::size_t offset = start + 42u; offset + 8u <= end; ++offset) {
      const auto point_count = ReadCachedPolylinePointCount(data, offset, end);
      if (!point_count)
        continue;
      const uint8_t record_type = data[offset];
      const std::size_t record_bytes =
          8u + static_cast<std::size_t>(*point_count) * 3u * sizeof(double);
      ++modern_records;
      if (record_type == kBreakOutType) {
        append_record(view.break_out_lines, offset, *point_count, record_type);
        offset += record_bytes - 1u;
        continue;
      }
      // The edge number is before the record. The hatch of cut faces has the
      // type of suppressed edges, but no number.
      constexpr uint8_t kHatchType = 0x01u;
      constexpr std::size_t kNumberBeforeRecord = 8u;
      if (record_type == kHatchType && *point_count == 2u &&
          ReadU32Le(data, offset - kNumberBeforeRecord) == 0xFFFFFFFFu) {
        view.has_suppressed_edge_cache = true;
        const Vec3 first = cached_point(offset, 0u);
        const Vec3 second = cached_point(offset, 1u);
        if (hatch_segments.insert(segment_key(first, second)).second)
          view.hatch_lines.push_back(
              {first, second, static_cast<uint64_t>(offset), record_type});
        offset += record_bytes - 1u;
        continue;
      }
      if (IsSuppressedCachedPolyline(record_type)) {
        view.has_suppressed_edge_cache = true;
        suppressed_records.emplace_back(offset, *point_count);
        if (record_type == 0x01u || record_type == 0x11u)
          append_record(view.suppressed_lines, offset, *point_count,
                        record_type);
        offset += record_bytes - 1u;
        continue;
      }
      if (!IsActiveCachedPolyline(record_type))
        continue;
      LineStyle style;
      if (IsHiddenCachedSegment(record_type))
        style.pattern = LinePattern::kHidden;
      emit_record(offset, *point_count, style, record_type);
      offset += record_bytes - 1u;
    }

    // Older versions use another record. Its fixed fields rule out chance
    // matches, while the four marker bytes above occasionally occur in the
    // coordinates of an old bucket. The format with more records is the real
    // one.
    const auto legacy64 = ReadLegacyPolylines(data, start + 42u, end, false);
    const auto legacy32 = ReadLegacyPolylines(data, start + 42u, end, true);
    const bool float32 = legacy32.size() > legacy64.size();
    const auto &legacy = float32 ? legacy32 : legacy64;
    if (legacy.size() > modern_records) {
      view.geometry.entities.clear();
      view.source_lines.clear();
      view.hatch_lines.clear();
      view.break_out_lines.clear();
      view.suppressed_lines.clear();
      view.has_suppressed_edge_cache = false;
      view.has_legacy_records = true;
      emitted_segments.clear();
      constexpr std::size_t kListsOffset = 48u;
      std::map<std::size_t, LegacyList> lists;
      for (const LegacyTrailer &trailer : kLegacyTrailers) {
        if (trailer.float32 != float32)
          continue;
        auto found = ReadLegacyLists(data, start + kListsOffset, end, trailer);
        if (found.size() > lists.size())
          lists = std::move(found);
      }
      // A bucket with nothing but hatch keeps it as edges.
      view.edges_are_sorted =
          std::any_of(lists.begin(), lists.end(),
                      [](const auto &entry) { return entry.second != kHatch; });
      if (!view.edges_are_sorted)
        lists.clear();
      const auto is_hidden = [&](const LegacyPolyline &record) {
        const auto list = lists.find(record.points);
        return list != lists.end() && (list->second == kHiddenSilhouettes ||
                                       list->second == kHiddenEdges);
      };
      // Of equal segments, the first one is kept. It shall be the visible one.
      auto sorted = legacy;
      std::stable_partition(
          sorted.begin(), sorted.end(),
          [&](const LegacyPolyline &record) { return !is_hidden(record); });
      for (const LegacyPolyline &record : sorted) {
        const std::size_t stride = float32 ? sizeof(float) : sizeof(double);
        const auto coordinate = [&](uint32_t point, std::size_t axis) {
          const std::size_t at =
              record.points +
              (static_cast<std::size_t>(point) * 3u + axis) * stride;
          return float32 ? static_cast<double>(ReadF32Le(data, at))
                         : ReadF64Le(data, at);
        };
        const auto point_at = [&](uint32_t point) {
          return Vec3{coordinate(point, 0u), coordinate(point, 1u),
                      coordinate(point, 2u)};
        };
        // The current record types of the same edges: 0x23 marks tangent ones.
        const uint8_t record_type = is_hidden(record) ? 0x33u
                                    : record.tangent  ? 0x23u
                                                      : 0x21u;
        const auto list = lists.find(record.points);
        if (list != lists.end() && list->second == kHatch) {
          for (uint32_t point = 1u; point < record.count; ++point) {
            const Vec3 from = point_at(point - 1u);
            const Vec3 to = point_at(point);
            if (hatch_segments.insert(segment_key(from, to)).second)
              view.hatch_lines.push_back(
                  {from, to, static_cast<uint64_t>(record.points - 12u), 0u});
          }
          continue;
        }
        LineStyle style;
        if (is_hidden(record))
          style.pattern = LinePattern::kHidden;
        Vec3 first = point_at(0u);
        for (uint32_t point = 1u; point < record.count; ++point) {
          const Vec3 second = point_at(point);
          emit_segment(first, second, style, record.points - 12u, record_type);
          first = second;
        }
      }
    }
    if (view.source_lines.empty() && !suppressed_records.empty()) {
      view.only_suppressed_edges = true;
      for (const auto &[offset, point_count] : suppressed_records) {
        // Bit 1 marks tangent edges, bit 4 those that are hidden.
        const bool tangent = (data[offset] & 0x02u) != 0u;
        emit_record(offset, point_count, LineStyle{}, tangent ? 0x23u : 0x21u);
      }
    }
    if (!view.source_lines.empty()) {
      views.push_back(std::move(view));
      continue;
    }
    // The bucket of a shaded view can be empty: its counters are all zero.
    constexpr std::size_t kCounterBytes = 64u;
    const auto counters =
        data.subspan(start + 42u, std::min(kCounterBytes, end - start - 42u));
    all_empty &= counters.size() == kCounterBytes &&
                 std::all_of(counters.begin(), counters.end(),
                             [](uint8_t value) { return value == 0u; });
  }
  if (views.empty() && !all_empty) {
    return Result<std::vector<CachedDrawingView>>::Err(
        "No confirmed cached edge records found in uiViewBucket_c");
  }
  return Result<std::vector<CachedDrawingView>>::Ok(std::move(views));
}

} // namespace openswx
