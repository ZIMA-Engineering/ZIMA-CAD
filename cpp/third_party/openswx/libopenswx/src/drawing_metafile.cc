// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_metafile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string_view>
#include <utility>
#include <variant>

#include "internal/record_reader.h"

namespace openswx::internal {
namespace {

using Bytes = std::span<const uint8_t>;

struct Pen {
  bool visible = true;
  uint32_t rgb = 0;
};

struct Brush {
  bool visible = true;
  uint32_t rgb = 0xFFFFFF;
};

struct Font {
  int height = 0;  // negative: size of the em square
  int escapement = 0;
  bool bold = false;
  bool italic = false;
  bool underline = false;
  bool ansi = true;
  std::string family;
};

/// Nothing depends on the contents of a palette, because bitmaps with palette
/// indices are not supported.
struct Palette {};

using Object = std::variant<Pen, Brush, Font, Palette>;

/// A rectangle in logical coordinates. The y axis points down.
struct Box {
  double left = -1e9;
  double top = -1e9;
  double right = 1e9;
  double bottom = 1e9;

  [[nodiscard]] Box Intersect(const Box& other) const {
    return {std::max(left, other.left), std::max(top, other.top),
            std::min(right, other.right), std::min(bottom, other.bottom)};
  }
  [[nodiscard]] bool IsEmpty() const { return left >= right || top >= bottom; }
  [[nodiscard]] bool Contains(Vec2 point) const {
    return point.x >= left && point.x <= right && point.y >= top &&
           point.y <= bottom;
  }
};

struct State {
  Pen pen;
  Brush brush;
  Font font;
  Box clip;
  Vec2 position;
  Vec2 origin;
  Vec2 extent;
  uint32_t text_rgb = 0;
  uint32_t background_rgb = 0xFFFFFF;
  uint32_t text_align = 0;
  bool opaque_background = true;
  bool winding = false;
};

void AppendUtf8(std::string& text, uint32_t code) {
  if (code < 0x80) {
    text.push_back(static_cast<char>(code));
  } else if (code < 0x800) {
    text.push_back(static_cast<char>(0xC0 | code >> 6));
    text.push_back(static_cast<char>(0x80 | (code & 0x3F)));
  } else {
    text.push_back(static_cast<char>(0xE0 | code >> 12));
    text.push_back(static_cast<char>(0x80 | (code >> 6 & 0x3F)));
    text.push_back(static_cast<char>(0x80 | (code & 0x3F)));
  }
}

/// Converts Windows-1252 to UTF-8.
std::string Decode(Bytes characters) {
  constexpr std::array<uint16_t, 32> kSpecial = {
      0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
      0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D,   0x017D, 0x8F,
      0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
      0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};
  std::string text;
  for (const uint8_t character : characters) {
    AppendUtf8(text, character >= 0x80 && character < 0xA0
                         ? kSpecial[character - 0x80u]
                         : character);
  }
  return text;
}

uint32_t ReadColor(RecordReader& record) {
  const uint32_t red = record.U8();
  const uint32_t green = record.U8();
  const uint32_t blue = record.U8();
  record.U8();
  return red << 16 | green << 8 | blue;
}

/// The part of a polygon inside a box. Parts that are only connected outside
/// the box stay connected along its border, which does not change the area.
std::vector<Vec2> CutPolygon(std::vector<Vec2> points, const Box& box) {
  const auto cut = [&](double Vec2::* axis, double limit, double sign) {
    std::vector<Vec2> kept;
    for (std::size_t index = 0; index < points.size(); ++index) {
      const Vec2 start = points[index];
      const Vec2 end = points[(index + 1) % points.size()];
      const double from = (start.*axis - limit) * sign;
      const double to = (end.*axis - limit) * sign;
      if (from >= 0) kept.push_back(start);
      if ((from < 0) != (to < 0)) {
        const double fraction = from / (from - to);
        kept.push_back({start.x + fraction * (end.x - start.x),
                        start.y + fraction * (end.y - start.y)});
      }
    }
    points = std::move(kept);
  };
  cut(&Vec2::x, box.left, 1);
  cut(&Vec2::x, box.right, -1);
  cut(&Vec2::y, box.top, 1);
  cut(&Vec2::y, box.bottom, -1);
  return points;
}

class Player {
 public:
  Player(const PictureFrame& frame, const std::string& source)
      : frame_(frame), source_(source) {}

  /// Returns false if the record is damaged or not supported.
  bool Play(uint32_t function, RecordReader record);

  std::vector<DrawingEntity> TakeEntities() && { return std::move(entities_); }

 private:
  [[nodiscard]] bool HasWindow() const {
    return state_.extent.x != 0 && state_.extent.y != 0;
  }
  /// The visible area: nothing is drawn outside the window.
  [[nodiscard]] Box Visible() const {
    const Vec2 first = state_.origin;
    const Vec2 last = {first.x + state_.extent.x, first.y + state_.extent.y};
    return state_.clip.Intersect(
        {std::min(first.x, last.x), std::min(first.y, last.y),
         std::max(first.x, last.x), std::max(first.y, last.y)});
  }
  [[nodiscard]] double ScaleX() const { return frame_.width / state_.extent.x; }
  [[nodiscard]] double ScaleY() const {
    return frame_.height / state_.extent.y;
  }
  [[nodiscard]] Vec2 ToSheet(Vec2 point) const {
    return {frame_.bottom_left.x + (point.x - state_.origin.x) * ScaleX(),
            frame_.bottom_left.y + frame_.height -
                (point.y - state_.origin.y) * ScaleY()};
  }

  bool AddObject(RecordReader& record, Object object);
  bool SelectObject(uint32_t index);
  void AddLine(Vec2 start, Vec2 end);
  void FillBox(Box box, uint32_t rgb);
  void AddPolygons(const std::vector<std::vector<Vec2>>& loops);
  bool AddText(RecordReader& record);
  bool AddBitmap(RecordReader& record, bool has_usage);

  PictureFrame frame_;
  std::string source_;
  State state_;
  std::vector<State> saved_;
  std::map<uint32_t, Object> objects_;
  std::vector<DrawingEntity> entities_;
};

bool Player::AddObject(RecordReader& record, Object object) {
  if (!record.ok()) return false;
  // A new object takes the first free number.
  uint32_t index = 0;
  while (objects_.contains(index)) ++index;
  objects_.emplace(index, std::move(object));
  return true;
}

bool Player::SelectObject(uint32_t index) {
  const auto found = objects_.find(index);
  if (found == objects_.end()) return false;
  if (const auto* pen = std::get_if<Pen>(&found->second)) state_.pen = *pen;
  if (const auto* brush = std::get_if<Brush>(&found->second))
    state_.brush = *brush;
  if (const auto* font = std::get_if<Font>(&found->second)) state_.font = *font;
  return true;
}

void Player::AddLine(Vec2 start, Vec2 end) {
  if (!state_.pen.visible) return;
  // Keep the part of the line between two parallel sides of the clip box.
  double first = 0;
  double last = 1;
  const Vec2 along = {end.x - start.x, end.y - start.y};
  const Box visible = Visible();
  const auto cut = [&](double from, double step, double low, double high) {
    if (step == 0) {
      if (from < low || from > high) last = -1;
      return;
    }
    const double a = (low - from) / step;
    const double b = (high - from) / step;
    first = std::max(first, std::min(a, b));
    last = std::min(last, std::max(a, b));
  };
  cut(start.x, along.x, visible.left, visible.right);
  cut(start.y, along.y, visible.top, visible.bottom);
  if (first >= last) return;
  Line2D line;
  line.start = ToSheet({start.x + first * along.x, start.y + first * along.y});
  line.end = ToSheet({start.x + last * along.x, start.y + last * along.y});
  line.style.rgb = state_.pen.rgb;
  line.source_table = source_;
  entities_.push_back(std::move(line));
}

void Player::FillBox(Box box, uint32_t rgb) {
  box = box.Intersect(Visible());
  if (box.IsEmpty()) return;
  FilledRegion2D region;
  region.loops = {{ToSheet({box.left, box.top}), ToSheet({box.right, box.top}),
                   ToSheet({box.right, box.bottom}),
                   ToSheet({box.left, box.bottom})}};
  region.rgb = rgb;
  region.source_table = source_;
  entities_.push_back(std::move(region));
}

void Player::AddPolygons(const std::vector<std::vector<Vec2>>& loops) {
  FilledRegion2D region;
  for (const std::vector<Vec2>& loop : loops) {
    std::vector<Vec2> visible = CutPolygon(loop, Visible());
    if (visible.size() < 3) continue;
    for (Vec2& point : visible) point = ToSheet(point);
    region.loops.push_back(std::move(visible));
  }
  if (state_.brush.visible && !region.loops.empty()) {
    region.rgb = state_.brush.rgb;
    region.winding = state_.winding;
    region.source_table = source_;
    entities_.push_back(std::move(region));
  }
  for (const std::vector<Vec2>& loop : loops) {
    for (std::size_t index = 0; index < loop.size(); ++index)
      AddLine(loop[index], loop[(index + 1) % loop.size()]);
  }
}

bool Player::AddText(RecordReader& record) {
  constexpr uint32_t kOpaque = 2;
  constexpr uint32_t kClipped = 4;
  constexpr uint32_t kBaseline = 24;
  // The height above the baseline in Arial, which hardly differs in other
  // common fonts.
  constexpr double kAscent = 0.905;
  Vec2 origin;
  origin.y = record.I16();
  origin.x = record.I16();
  const std::size_t count = record.U16();
  const uint32_t options = record.U16();
  if ((options & ~(kOpaque | kClipped)) != 0) return false;
  if (options != 0) {
    Box box;
    box.left = record.I16();
    box.top = record.I16();
    box.right = record.I16();
    box.bottom = record.I16();
    if ((options & kOpaque) != 0) FillBox(box, state_.background_rgb);
  }
  const Bytes characters = record.Take(count);
  record.Take(count % 2);
  if (!record.ok()) return false;
  if (std::all_of(characters.begin(), characters.end(),
                  [](uint8_t character) { return character == ' '; }))
    return true;
  const Font& font = state_.font;
  const bool ascii =
      std::all_of(characters.begin(), characters.end(),
                  [](uint8_t character) { return character < 0x80; });
  if (font.height >= 0 || font.escapement != 0 || (!font.ansi && !ascii) ||
      (state_.text_align != 0 && state_.text_align != kBaseline) ||
      (state_.opaque_background && state_.background_rgb != 0xFFFFFF))
    return false;

  // The distances between the characters are optional.
  double width = 0;
  if (!record.rest().empty()) {
    for (std::size_t index = 0; index < count; ++index) width += record.I16();
    if (!record.ok() || width <= 0) return false;
  }
  if (state_.text_align == 0) origin.y -= kAscent * font.height;
  // Cells may cut off a part of the space around the text.
  const Box line = {origin.x, origin.y + font.height, origin.x + width + 1,
                    origin.y};
  if (line.Intersect(Visible()).IsEmpty()) return true;
  TextAnnotation text;
  text.text = Decode(characters);
  text.origin = ToSheet(origin);
  text.height = std::abs(font.height * ScaleY());
  text.height_is_cap_height = false;
  text.rendered_width = std::abs(width * ScaleX());
  text.font_family = font.family;
  text.bold = font.bold;
  text.italic = font.italic;
  text.underline = font.underline;
  text.rgb = state_.text_rgb;
  text.source_table = source_;
  entities_.push_back(std::move(text));
  return true;
}

bool Player::AddBitmap(RecordReader& record, bool has_usage) {
  constexpr uint32_t kCopyPixels = 0x00CC0020;
  constexpr uint32_t kCombinePixels = 0x00EE0086;
  const uint32_t operation = record.U32();
  if (has_usage && record.U16() != 0) return false;
  // Height, width, y and x in the bitmap and in the picture.
  std::array<int, 8> box{};
  for (int& value : box) value = record.I16();
  auto image = ReadBitmap(record.rest(), 0);
  if (!record.ok() || !image) return false;
  if (operation == kCombinePixels) {
    // Black pixels do not change the picture.
    for (std::size_t index = 0; index < image->rgba.size(); ++index) {
      if (index % 4 != 3 && image->rgba[index] != 0) return false;
    }
    return true;
  }
  // Bitmaps are often one unit larger than the window.
  constexpr double kTolerance = 2;
  Box visible = Visible();
  visible.left -= kTolerance;
  visible.top -= kTolerance;
  visible.right += kTolerance;
  visible.bottom += kTolerance;
  const Vec2 first = {static_cast<double>(box[7]), static_cast<double>(box[6])};
  const Vec2 last = {first.x + box[5], first.y + box[4]};
  if (operation != kCopyPixels || box[2] != 0 || box[3] != 0 || box[4] <= 0 ||
      box[5] <= 0 || box[0] < 0 || box[1] < 0 ||
      image->pixel_height != static_cast<uint32_t>(box[0]) ||
      image->pixel_width != static_cast<uint32_t>(box[1]) ||
      !visible.Contains(first) || !visible.Contains(last))
    return false;
  // A negative scale would mirror the bitmap.
  if (ScaleX() < 0 || ScaleY() < 0) return false;
  image->bottom_left = ToSheet({first.x, last.y});
  image->width = box[5] * ScaleX();
  image->height = box[4] * ScaleY();
  image->source_table = source_;
  entities_.push_back(std::move(*image));
  return true;
}

bool Player::Play(uint32_t function, RecordReader record) {
  constexpr std::size_t kMaximumDepth = 1000;
  switch (function) {
    case 0x0626:  // Escape: for printers, and comments
    case 0x0107:  // SetStretchBltMode
    case 0x0234:  // SelectPalette
    case 0x0035:  // RealizePalette
      return true;
    case 0x00F7:  // CreatePalette
      return AddObject(record, Palette{});
    case 0x0103: {  // SetMapMode: the window fills the frame
      constexpr uint32_t kIsotropic = 7;
      constexpr uint32_t kAnisotropic = 8;
      const uint32_t mode = record.U16();
      return mode == kIsotropic || mode == kAnisotropic;
    }
    case 0x020B:  // SetWindowOrg
      state_.origin.y = record.I16();
      state_.origin.x = record.I16();
      return record.ok();
    case 0x020C:  // SetWindowExt
      state_.extent.y = record.I16();
      state_.extent.x = record.I16();
      return record.ok() && HasWindow();
    case 0x0104: {  // SetROP2
      constexpr uint32_t kCopyPen = 13;
      return record.U16() == kCopyPen;
    }
    case 0x0102:  // SetBkMode
      state_.opaque_background = record.U16() == 2;
      return record.ok();
    case 0x0106:  // SetPolyFillMode
      state_.winding = record.U16() == 2;
      return record.ok();
    case 0x0209:  // SetTextColor
      state_.text_rgb = ReadColor(record);
      return record.ok();
    case 0x0201:  // SetBkColor
      state_.background_rgb = ReadColor(record);
      return record.ok();
    case 0x012E:  // SetTextAlign
      state_.text_align = record.U16();
      return record.ok();
    case 0x001E:  // SaveDC
      if (saved_.size() >= kMaximumDepth) return false;
      saved_.push_back(state_);
      return true;
    case 0x0127:  // RestoreDC
      if (record.I16() != -1 || saved_.empty()) return false;
      state_ = std::move(saved_.back());
      saved_.pop_back();
      return true;
    case 0x012C:  // SelectClipRegion: only "no region"
      state_.clip = {};
      return record.U16() == 0;
    case 0x0416: {  // IntersectClipRect
      Box box;
      box.bottom = record.I16();
      box.right = record.I16();
      box.top = record.I16();
      box.left = record.I16();
      state_.clip = state_.clip.Intersect(box);
      return record.ok();
    }
    case 0x02FA: {  // CreatePenIndirect
      constexpr uint32_t kInvisible = 5;
      const uint32_t style = record.U16();
      record.Take(4);
      Pen pen;
      pen.visible = style != kInvisible;
      pen.rgb = ReadColor(record);
      return (style == 0 || style == kInvisible) && AddObject(record, pen);
    }
    case 0x02FC: {  // CreateBrushIndirect
      constexpr uint32_t kInvisible = 1;
      const uint32_t style = record.U16();
      Brush brush;
      brush.visible = style != kInvisible;
      brush.rgb = ReadColor(record);
      return (style == 0 || style == kInvisible) && AddObject(record, brush);
    }
    case 0x02FB: {  // CreateFontIndirect
      constexpr int kBold = 600;
      Font font;
      font.height = record.I16();
      record.Take(2);
      font.escapement = record.I16();
      record.Take(2);
      font.bold = record.I16() >= kBold;
      font.italic = record.U8() != 0;
      font.underline = record.U8() != 0;
      record.Take(1);
      font.ansi = record.U8() == 0;
      record.Take(4);
      const Bytes name = record.rest();
      font.family = Decode(name.first(static_cast<std::size_t>(
          std::find(name.begin(), name.end(), 0) - name.begin())));
      return AddObject(record, std::move(font));
    }
    case 0x012D:  // SelectObject
      return SelectObject(record.U16()) && record.ok();
    case 0x01F0:  // DeleteObject
      return objects_.erase(record.U16()) == 1 && record.ok();
    default:
      break;
  }

  // The other records draw.
  if (!HasWindow()) return false;
  const auto read_point = [&] {
    const double x = record.I16();
    return Vec2{x, static_cast<double>(record.I16())};
  };
  switch (function) {
    case 0x0214:    // MoveTo
    case 0x0213: {  // LineTo
      Vec2 point;
      point.y = record.I16();
      point.x = record.I16();
      if (!record.ok()) return false;
      if (function == 0x0213) AddLine(state_.position, point);
      state_.position = point;
      return true;
    }
    case 0x0324: {  // Polygon
      std::vector<Vec2> loop(record.U16());
      for (Vec2& point : loop) point = read_point();
      if (!record.ok()) return false;
      AddPolygons({std::move(loop)});
      return true;
    }
    case 0x0538: {  // PolyPolygon
      std::vector<std::vector<Vec2>> loops(record.U16());
      for (std::vector<Vec2>& loop : loops) loop.resize(record.U16());
      for (std::vector<Vec2>& loop : loops) {
        for (Vec2& point : loop) point = read_point();
        if (!record.ok()) return false;
      }
      AddPolygons(loops);
      return record.ok();
    }
    case 0x0A32:  // ExtTextOut
      return AddText(record);
    case 0x0940: {  // DibBitBlt without a bitmap: fill a box with the brush
      constexpr std::size_t kParameterBytes = 18;
      constexpr uint32_t kCopyBrush = 0x00F00021;
      if (record.rest().size() != kParameterBytes || record.U32() != kCopyBrush)
        return false;
      record.Take(6);
      const double height = record.I16();
      const double width = record.I16();
      Box box;
      box.top = record.I16();
      box.left = record.I16();
      box.bottom = box.top + height;
      box.right = box.left + width;
      if (state_.brush.visible) FillBox(box, state_.brush.rgb);
      return true;
    }
    case 0x0B41:  // DibStretchBlt
      return AddBitmap(record, false);
    case 0x0F43:  // StretchDib
      return AddBitmap(record, true);
    default:
      return false;
  }
}

}  // namespace

std::optional<RasterImage2D> ReadBitmap(std::span<const uint8_t> data,
                                        std::size_t pixel_offset) {
  constexpr std::size_t kHeaderBytes = 40;
  constexpr uint32_t kMaximumSide = 16384;
  RecordReader header(data);
  const std::size_t header_bytes = header.U32();
  const uint32_t width = header.U32();
  const uint32_t stored_height = header.U32();
  header.Take(2);
  const uint32_t bits = header.U16();
  const uint32_t compression = header.U32();
  header.Take(12);
  std::size_t colors = header.U32();
  header.Take(4);
  // Rows from the top down have a negative height.
  const bool top_down = stored_height > 0x7FFFFFFFu;
  const uint32_t height = top_down ? 0u - stored_height : stored_height;
  if (!header.ok() || header_bytes < kHeaderBytes ||
      header_bytes > data.size() || compression != 0 || width == 0 ||
      height == 0 || width > kMaximumSide || height > kMaximumSide)
    return std::nullopt;
  if (bits != 1 && bits != 4 && bits != 8 && bits != 24 && bits != 32)
    return std::nullopt;
  if (colors == 0 && bits <= 8) colors = std::size_t{1} << bits;
  if (colors > 256) return std::nullopt;
  const std::size_t palette_end = header_bytes + colors * 4;
  if (pixel_offset == 0) pixel_offset = palette_end;
  const std::size_t row_bytes =
      (static_cast<std::size_t>(width) * bits + 31) / 32 * 4;
  if (palette_end > data.size() || pixel_offset < palette_end ||
      pixel_offset > data.size() ||
      row_bytes * height > data.size() - pixel_offset)
    return std::nullopt;

  RasterImage2D image;
  image.pixel_width = width;
  image.pixel_height = height;
  image.rgba.reserve(static_cast<std::size_t>(width) * height * 4);
  for (uint32_t row = 0; row < height; ++row) {
    const Bytes source = data.subspan(
        pixel_offset + row_bytes * (top_down ? row : height - 1 - row),
        row_bytes);
    for (std::size_t column = 0; column < width; ++column) {
      Bytes color;
      if (bits <= 8) {
        const std::size_t bit = column * bits;
        const std::size_t index =
            source[bit / 8] >> (8 - bits - bit % 8) & ((1u << bits) - 1);
        if (index >= colors) return std::nullopt;
        color = data.subspan(header_bytes + index * 4, 3);
      } else {
        color = source.subspan(column * bits / 8, 3);
      }
      image.rgba.insert(image.rgba.end(),
                        {color[2], color[1], color[0], uint8_t{0xFF}});
    }
  }
  return image;
}

std::optional<std::vector<DrawingEntity>> ReadMetafile(
    Bytes data, const PictureFrame& frame, const std::string& source) {
  constexpr std::size_t kHeaderBytes = 18;
  constexpr std::size_t kRecordHeaderBytes = 6;
  RecordReader reader(data);
  reader.Take(kHeaderBytes);
  Player player(frame, source);
  while (reader.ok()) {
    // The size of a record counts 16-bit words, including the header.
    const std::size_t words = reader.U32();
    const uint32_t function = reader.U16();
    if (!reader.ok() || words < kRecordHeaderBytes / 2) return std::nullopt;
    if (function == 0) return std::move(player).TakeEntities();
    const RecordReader record(reader.Take(words * 2 - kRecordHeaderBytes));
    if (!reader.ok() || !player.Play(function, record)) return std::nullopt;
  }
  return std::nullopt;
}

}  // namespace openswx::internal
