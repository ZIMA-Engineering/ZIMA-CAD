// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing_metafile.h"
#include "internal/compound_file.h"
#include "internal/record_reader.h"
#include "openswx/drawing_geometry.h"

namespace openswx {
namespace {

using Bytes = std::span<const uint8_t>;
using internal::RecordReader;

using Entities = std::optional<std::vector<DrawingEntity>>;

struct Picture {
  internal::PictureFrame frame;
  std::string source;
};

Entities ReadBitmapFile(Bytes data, const Picture& picture) {
  constexpr std::size_t kFileHeaderBytes = 14;
  RecordReader file(data);
  const Bytes magic = file.Take(2);
  file.Take(8);
  const std::size_t pixel_offset = file.U32();
  if (!file.ok() || magic[0] != 'B' || magic[1] != 'M' ||
      pixel_offset <= kFileHeaderBytes)
    return std::nullopt;
  auto image =
      internal::ReadBitmap(file.rest(), pixel_offset - kFileHeaderBytes);
  if (!image) return std::nullopt;
  image->bottom_left = picture.frame.bottom_left;
  image->width = picture.frame.width;
  image->height = picture.frame.height;
  image->source_table = picture.source;
  return std::vector<DrawingEntity>{std::move(*image)};
}

/// The metafile that a program stored as the picture of its object.
Entities ReadPresentation(Bytes stream, const Picture& picture) {
  constexpr uint32_t kStandardFormat = 0xFFFFFFFF;
  constexpr uint32_t kMetafile = 3;
  constexpr uint32_t kContentAspect = 1;
  RecordReader reader(stream);
  if (reader.U32() != kStandardFormat || reader.U32() != kMetafile)
    return std::nullopt;
  // The target device is empty: its size includes the size itself.
  if (reader.U32() != 4) return std::nullopt;
  // Pictures for other purposes, such as icons, can be outdated.
  if (reader.U32() != kContentAspect) return std::nullopt;
  reader.Take(20);  // index, flags, reserved, width and height
  const Bytes metafile = reader.Take(reader.U32());
  if (!reader.ok()) return std::nullopt;
  return internal::ReadMetafile(metafile, picture.frame, picture.source);
}

/// A static picture: a bitmap file or a metafile with a placeable header.
Entities ReadStaticPicture(Bytes stream, const Picture& picture) {
  constexpr uint32_t kPlaceableKey = 0x9AC6CDD7;
  constexpr std::size_t kPlaceableHeaderBytes = 22;
  if (RecordReader(stream).U32() == kPlaceableKey &&
      stream.size() > kPlaceableHeaderBytes)
    return internal::ReadMetafile(stream.subspan(kPlaceableHeaderBytes),
                                  picture.frame, picture.source);
  return ReadBitmapFile(stream, picture);
}

Entities ReadObject(Bytes compound_file, const Picture& picture) {
  const auto root = internal::ReadCompoundFile(compound_file);
  if (!root) return std::nullopt;
  const auto find = [&](std::u16string_view name) {
    const auto entry = std::find_if(
        root->children.begin(), root->children.end(), [&](const auto& child) {
          return !child.is_storage && child.name == name;
        });
    return entry != root->children.end() ? Bytes(entry->data) : Bytes();
  };
  // The first four bytes of a native object are its size.
  if (const Bytes native = find(u"\u0001Ole10Native"); native.size() > 4) {
    if (auto entities = ReadBitmapFile(native.subspan(4), picture))
      return entities;
  }
  if (auto entities = ReadPresentation(find(u"\u0002OlePres000"), picture))
    return entities;
  return ReadStaticPicture(find(u"CONTENTS"), picture);
}

bool IsPlausible(Vec2 point) {
  constexpr double kMaximum = 5.0;  // metres
  return std::isfinite(point.x) && std::isfinite(point.y) &&
         std::abs(point.x) <= kMaximum && std::abs(point.y) <= kMaximum;
}

}  // namespace

Result<OleItems> DrawingGeometryReader::ReadOleItems(Bytes stream) {
  constexpr uint32_t kNewClass = 0xFFFF;
  constexpr uint32_t kKnownClass = 0x8001;
  constexpr std::string_view kClassName = "CRectItem";
  constexpr std::array<uint8_t, 3> kStringMarker = {0xFF, 0xFE, 0xFF};
  const auto error = [] {
    return Result<OleItems>::Err("OLE items have an unknown layout");
  };
  OleItems items;
  if (stream.empty()) return Result<OleItems>::Ok(std::move(items));
  RecordReader reader(stream);
  const uint32_t count = reader.U32();
  if (!reader.ok()) return error();
  for (uint32_t index = 0; index < count; ++index) {
    const uint32_t tag = reader.U16();
    if (tag == kNewClass && index == 0) {
      reader.Take(2);
      const Bytes name = reader.Take(reader.U16());
      if (!std::equal(name.begin(), name.end(), kClassName.begin(),
                      kClassName.end()))
        return error();
    } else if (tag != kKnownClass || index == 0) {
      return error();
    }
    reader.Take(4);
    const uint32_t number = reader.U32();
    // An item without an object has only the rectangle.
    Bytes object;
    RecordReader ahead = reader;
    const bool known_flags = ahead.U32() <= 1 && ahead.U16() <= 1;
    if (ahead.U32() == 1 && known_flags) {
      object = ahead.Take(ahead.U32());
      reader = ahead;
    }
    // Flags, two opposite corners in sheet metres, the size in 0.01 mm, more
    // flags, two scales and a name.
    reader.Take(2);
    std::array<double, 6> corners{};
    for (double& value : corners) value = reader.F64();
    reader.Take(54);
    const Bytes marker = reader.Take(kStringMarker.size());
    if (!std::equal(marker.begin(), marker.end(), kStringMarker.begin(),
                    kStringMarker.end()))
      return error();
    reader.Take(reader.U8() * std::size_t{2});
    reader.Take(12);
    if (!reader.ok()) return error();
    if (object.empty()) continue;

    const Vec2 first = {corners[0], corners[1]};
    const Vec2 second = {corners[3], corners[4]};
    Picture picture;
    picture.frame.bottom_left = {std::min(first.x, second.x),
                                 std::min(first.y, second.y)};
    picture.frame.width = std::abs(first.x - second.x);
    picture.frame.height = std::abs(first.y - second.y);
    picture.source = "Contents/OleItems/" + std::to_string(number);
    const bool placed = IsPlausible(first) && IsPlausible(second) &&
                        first.x != second.x && first.y != second.y;
    auto entities = placed ? ReadObject(object, picture) : std::nullopt;
    if (!entities) {
      items.unsupported.push_back(number);
      continue;
    }
    std::move(entities->begin(), entities->end(),
              std::back_inserter(items.entities));
  }
  return Result<OleItems>::Ok(std::move(items));
}

}  // namespace openswx
