// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "openswx/mates.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include <utility>

#include "internal/utf16.h"

namespace openswx {
namespace {
// The stream is a part of an MFC archive. Its objects have no length, so the
// mates are found by the fixed beginning of their records, and the number of
// mates at the start of the stream confirms the result.
//
// A record starts with its class, the class of the name object and the name. A
// class is declared by its name once and is a number later. The numbers count
// classes and objects in the order of their appearance.
constexpr uint32_t kNoId = 0xffffffff;
constexpr std::size_t kNotFound = static_cast<std::size_t>(-1);

class Bytes {
 public:
  explicit Bytes(std::span<const uint8_t> data) : data_(data) {}
  [[nodiscard]] std::size_t size() const { return data_.size(); }
  // Reads behind the end are zero.
  [[nodiscard]] uint8_t U8(std::size_t at) const {
    return at < data_.size() ? data_[at] : uint8_t{0};
  }
  [[nodiscard]] uint32_t U16(std::size_t at) const {
    return U8(at) | static_cast<uint32_t>(U8(at + 1)) << 8;
  }
  [[nodiscard]] uint32_t U32(std::size_t at) const {
    return U16(at) | U16(at + 2) << 16;
  }
  [[nodiscard]] double F64(std::size_t at) const {
    const uint64_t bits = U32(at) | static_cast<uint64_t>(U32(at + 4)) << 32;
    double value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
  }
  [[nodiscard]] std::string_view Text(std::size_t at, std::size_t size) const {
    if (at > data_.size() || size > data_.size() - at) return {};
    return {reinterpret_cast<const char*>(data_.data()) + at, size};
  }

 private:
  std::span<const uint8_t> data_;
};

struct String {
  std::size_t start = 0;  // of the frame
  std::size_t end = 0;    // behind the characters
  std::string text;
};
// Every nonempty framed string: FF FE FF, the number of units and the units.
std::vector<String> FindStrings(const Bytes& data) {
  std::vector<String> result;
  for (std::size_t at = 0; at + 4 <= data.size(); ++at) {
    if (data.U8(at) != 0xff || data.U8(at + 1) != 0xfe ||
        data.U8(at + 2) != 0xff)
      continue;
    std::size_t units = data.U8(at + 3), first = at + 4;
    if (units == 0xff) {
      units = data.U16(at + 4);
      first = at + 6;
    }
    if (units == 0 || units > (data.size() - std::min(data.size(), first)) / 2)
      continue;
    std::u16string text(units, u'\0');
    for (std::size_t i = 0; i < units; ++i)
      text[i] = static_cast<char16_t>(data.U16(first + 2 * i));
    result.push_back({at, first + 2 * units, internal::ToUtf8(text)});
  }
  return result;
}

struct Declaration {
  std::size_t start = 0;
  std::size_t end = 0;
  std::string_view name;
};
bool IsIdentifier(std::string_view text) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') || ch == '_';
  });
}
std::vector<Declaration> FindDeclarations(const Bytes& data) {
  std::vector<Declaration> result;
  for (std::size_t at = 0; at + 6 < data.size(); ++at) {
    if (data.U32(at) != 0x0001ffff) continue;
    const auto name = data.Text(at + 6, data.U16(at + 4));
    if (name.size() < 3 || name.size() > 64 || !IsIdentifier(name)) continue;
    result.push_back({at, at + 6 + name.size(), name});
  }
  return result;
}

struct Record {
  uint32_t id = 0;
  const String* name = nullptr;
  std::size_t declaration = kNotFound;  // class declared in place
  uint32_t class_number = 0;            // otherwise the number of the class
  std::size_t end = 0;                  // of the record
  const String* parameter = nullptr;    // the dimension of the mate
  std::string_view class_name;
};
// The flags behind the name of an object. Only some of their bits vary.
bool HasNameFlags(const Bytes& data, std::size_t at) {
  return data.U16(at + 2) == 0 && data.U16(at + 5) == 0 &&
         (data.U8(at + 7) == 0x40 || data.U8(at + 7) == 0xc0);
}

class Reader {
 public:
  explicit Reader(std::span<const uint8_t> stream)
      : data_(stream),
        strings_(FindStrings(data_)),
        declarations_(FindDeclarations(data_)) {}

  Result<std::vector<Mate>> Read() {
    using Return = Result<std::vector<Mate>>;
    // Newer files store the number of the first class before the mate count.
    std::size_t count = 0;
    if (data_.size() == 2 || (data_.size() > 4 && data_.U16(2) == 0xffff)) {
      count = data_.U16(0);
    } else if (data_.size() >= 6) {
      first_number_ = data_.U32(0);
      count = data_.U16(4);
    } else {
      return Return::Err("The list of mates is truncated");
    }
    FindRecords();
    FindClasses();
    RemoveParts();
    if (records_.size() != count)
      return Return::Err("The list of mates has " + std::to_string(count) +
                         " entries, but " + std::to_string(records_.size()) +
                         " were found");
    std::vector<Mate> mates;
    for (const auto& record : records_) mates.push_back(Convert(record));
    return Return::Ok(std::move(mates));
  }

 private:
  void FindRecords() {
    for (const auto& string : strings_) {
      if (string.end + 12 > data_.size() || !HasNameFlags(data_, string.end))
        continue;
      const auto id = data_.U32(string.end + 8);
      if (id == kNoId) {
        // A dimension belongs to the mate before it.
        if (!records_.empty() && !records_.back().parameter)
          records_.back().parameter = &string;
        continue;
      }
      Record record;
      record.id = id;
      record.name = &string;
      // Before the name is the class of the name object.
      auto at = string.start;
      const auto declared = DeclarationBefore(at);
      if (declared != kNotFound) {
        at = declarations_[declared].start;
      } else if (at >= 2 && IsNumber(at - 2)) {
        at -= 2;
      } else {
        continue;
      }
      record.declaration = DeclarationBefore(at);
      if (record.declaration == kNotFound) {
        if (at < 2 || !IsNumber(at - 2)) continue;
        record.class_number = data_.U16(at - 2) & 0x7fff;
      }
      if (!records_.empty()) records_.back().end = string.start;
      records_.push_back(std::move(record));
    }
    if (!records_.empty()) records_.back().end = data_.size();
  }
  [[nodiscard]] bool IsNumber(std::size_t at) const {
    return data_.U16(at) > 0x8000 && data_.U16(at) != 0xffff;
  }
  [[nodiscard]] std::size_t DeclarationBefore(std::size_t end) const {
    const auto found = std::lower_bound(
        declarations_.begin(), declarations_.end(), end,
        [](const Declaration& value, std::size_t at) { return value.end < at; });
    return found != declarations_.end() && found->end == end
               ? static_cast<std::size_t>(found - declarations_.begin())
               : kNotFound;
  }

  // Assigns the class numbers to the declared classes. Both have the same
  // order, a class is declared before its number is used, and the numbers
  // differ by at least two for each declaration in between, because the object
  // of the class is counted as well. A number stays unknown if several classes
  // are possible.
  void FindClasses() {
    struct Declared {
      std::size_t record, declaration;
      bool dimension;
    };
    struct Used {
      uint32_t number;
      std::size_t first_record;
      bool dimension;
    };
    std::vector<Declared> declared;
    std::map<uint32_t, Used> numbers;
    for (std::size_t i = 0; i < records_.size(); ++i) {
      auto& record = records_[i];
      if (record.declaration != kNotFound) {
        record.class_name = declarations_[record.declaration].name;
        declared.push_back({i, record.declaration,
                            record.class_name.ends_with("Dim_c")});
      } else if (!first_number_ || record.class_number >= *first_number_) {
        auto& used = numbers
                         .try_emplace(record.class_number,
                                      Used{record.class_number, i, false})
                         .first->second;
        used.dimension = used.dimension || record.parameter != nullptr;
      }
    }
    std::vector<Used> used;
    for (const auto& [number, value] : numbers) used.push_back(value);
    // More mate classes than SolidWorks has: the stream is damaged.
    if (used.empty() || declared.empty() || used.size() > 64 ||
        declared.size() > 64)
      return;
    const auto fits = [&](const Used& u, const Declared& d) {
      if (d.record >= u.first_record || d.dimension != u.dimension) return false;
      if (!first_number_) return true;
      return u.number >= *first_number_ + 2 * d.declaration &&
             (d.declaration == 0) == (u.number == *first_number_);
    };
    const auto follows = [&](std::size_t u, std::size_t a, std::size_t b) {
      return a < b && used[u + 1].number - used[u].number >=
                          2 * (declared[b].declaration -
                               declared[a].declaration);
    };
    using Row = std::vector<bool>;
    std::vector<Row> before(used.size(), Row(declared.size()));
    auto after = before;
    for (std::size_t u = 0; u < used.size(); ++u)
      for (std::size_t d = 0; d < declared.size(); ++d) {
        if (!fits(used[u], declared[d])) continue;
        bool possible = u == 0;
        for (std::size_t p = 0; p < d && !possible; ++p)
          possible = before[u - 1][p] && follows(u - 1, p, d);
        before[u][d] = possible;
      }
    for (std::size_t u = used.size(); u-- > 0;)
      for (std::size_t d = 0; d < declared.size(); ++d) {
        if (!fits(used[u], declared[d])) continue;
        bool possible = u + 1 == used.size();
        for (std::size_t n = d + 1; n < declared.size() && !possible; ++n)
          possible = after[u + 1][n] && follows(u, d, n);
        after[u][d] = possible;
      }
    std::map<uint32_t, std::string_view> names;
    for (std::size_t u = 0; u < used.size(); ++u) {
      std::set<std::string_view> possible;
      for (std::size_t d = 0; d < declared.size(); ++d)
        if (before[u][d] && after[u][d])
          possible.insert(declarations_[declared[d].declaration].name);
      if (possible.size() == 1) names[used[u].number] = *possible.begin();
    }
    for (auto& record : records_)
      if (record.declaration == kNotFound)
        if (const auto found = names.find(record.class_number);
            found != names.end())
          record.class_name = found->second;
  }

  // An in-place mate can contain three mates with the numbers before its own.
  // They are not counted.
  void RemoveParts() {
    std::vector<Record> result;
    uint32_t parent = 0;
    for (auto& record : records_) {
      if (record.id < parent && parent - record.id <= 3) continue;
      parent = record.class_name == "moMateInPlace" ? record.id : 0;
      result.push_back(std::move(record));
    }
    records_ = std::move(result);
  }

  [[nodiscard]] Mate Convert(const Record& record) const {
    static constexpr std::array<std::pair<std::string_view, MateType>, 16>
        kTypes{{{"moMateCoincident", MateType::kCoincident},
                {"moMateConcentric", MateType::kConcentric},
                {"moMateParallel", MateType::kParallel},
                {"moMatePerpendicular", MateType::kPerpendicular},
                {"moMateTangent", MateType::kTangent},
                {"moMateDistanceDim_c", MateType::kDistance},
                {"moMateLimitDistanceDim_c", MateType::kDistance},
                {"moMatePlanarAngleDim_c", MateType::kAngle},
                {"moMateLimitPlanarAngleDim_c", MateType::kAngle},
                {"moMateSymmetric", MateType::kSymmetric},
                {"moMateWidth", MateType::kWidth},
                {"moMateSlot", MateType::kSlot},
                {"moMatePath_c", MateType::kPath},
                {"moMateLock_c", MateType::kLock},
                {"moMateCoordinate", MateType::kCoordinate},
                {"moMateInPlace", MateType::kInPlace}}};
    Mate mate;
    mate.id = record.id;
    mate.name = record.name->text;
    mate.class_name = record.class_name;
    for (const auto& [name, type] : kTypes)
      if (name == record.class_name) mate.type = type;
    mate.has_limits = record.class_name.starts_with("moMateLimit");

    const auto end = record.name->end;
    const auto flag = SuppressionPlace(end);
    if (flag && data_.U32(end + *flag) <= 1)
      mate.suppressed = data_.U32(end + *flag) == 1;
    mate.alignment = Alignment(record);
    if (record.parameter && flag) {
      const auto place = ValuePlace(*record.parameter, *flag);
      if (place) mate.value = Number(*place);
      if (mate.value && mate.has_limits) ReadLimits(*place + 8, mate);
    }
    for (const auto& string : strings_)
      if (string.start >= end && string.end <= record.end)
        AddComponent(string.text, mate.components);
    return mate;
  }
  [[nodiscard]] bool HasEmptyString(std::size_t at) const {
    return data_.U32(at) == 0x00fffeff;
  }
  // Place of the suppression behind the name. There are three layouts: first a
  // word and later an empty string were added before it. Eight bytes behind it
  // is a number of at least 101.
  [[nodiscard]] std::optional<std::size_t> SuppressionPlace(
      std::size_t end) const {
    constexpr uint32_t kFirst = 101;
    if (HasEmptyString(end + 16))
      return data_.U32(end + 40) >= kFirst ? std::optional<std::size_t>(32)
                                           : std::nullopt;
    if (data_.U32(end + 32) >= kFirst) return 24;
    if (data_.U32(end + 32) == 0 && data_.U32(end + 36) >= kFirst) return 28;
    return std::nullopt;
  }
  // The head of the operands: the alignment, a flag, zero bytes and the number
  // of operands, followed by the class of the first one. Exactly one of the
  // known places must have the form that belongs to it.
  [[nodiscard]] std::optional<MateAlignment> Alignment(
      const Record& record) const {
    struct Place {
      std::size_t offset;
      bool empty_string, old_form;
    };
    static constexpr std::array<Place, 6> kPlaces{{{139, false, true},
                                                   {143, false, true},
                                                   {151, true, true},
                                                   {159, true, true},
                                                   {159, true, false},
                                                   {163, true, false}}};
    const bool empty_string = HasEmptyString(record.name->end + 16);
    std::optional<MateAlignment> result;
    for (const auto& place : kPlaces) {
      const auto at = record.name->end + place.offset;
      if (place.empty_string != empty_string || at + 17 > record.end ||
          data_.U16(at) > 2 || data_.U8(at + 2) > 1 || data_.U16(at + 3) != 0)
        continue;
      const auto operands = [&](std::size_t offset, std::size_t first) {
        const auto count = data_.U32(at + offset);
        return count >= 1 && count <= 8 &&
               (IsNumber(at + first) || data_.U32(at + first) == 0x0001ffff);
      };
      const bool matches =
          place.old_form
              ? data_.U16(at + 5) == 0 && operands(7, 11)
              : (data_.U32(at + 9) == 0 && operands(5, 13)) ||
                    // Without operands, the selected entities follow.
                    (data_.U32(at + 5) == 0 && data_.U16(at + 9) == 0 &&
                     operands(11, 15));
      if (!matches) continue;
      if (result) return std::nullopt;
      result = static_cast<MateAlignment>(data_.U16(at));
    }
    return result;
  }
  // The layout of the dimension is that of its mate.
  [[nodiscard]] std::optional<std::size_t> ValuePlace(
      const String& parameter, std::size_t suppression) const {
    if (HasEmptyString(parameter.end + 16) != (suppression == 32))
      return std::nullopt;
    return parameter.end + suppression - 10;
  }
  [[nodiscard]] std::optional<double> Number(std::size_t at) const {
    if (at + 8 > data_.size()) return std::nullopt;
    const auto value = data_.F64(at);
    if (value != 0 && !std::isnormal(value)) return std::nullopt;
    return value;
  }
  // The limits are the tolerance of the dimension: a zero byte, the class, the
  // kind of tolerance, a zero word and the upper and lower deviation.
  void ReadLimits(std::size_t at, Mate& mate) const {
    if (data_.U8(at) != 0) return;
    ++at;
    if (IsNumber(at)) {
      at += 2;
    } else {
      constexpr std::string_view kClass = "moDimTolerance_c";
      if (data_.U32(at) != 0x0001ffff || data_.U16(at + 4) != kClass.size() ||
          data_.Text(at + 6, kClass.size()) != kClass)
        return;
      at += 6 + kClass.size();
    }
    constexpr uint32_t kLimits = 3;
    if (data_.U32(at) != kLimits || data_.U32(at + 4) != 0) return;
    const auto upper = Number(at + 8), lower = Number(at + 16);
    if (!upper || !lower || *lower > *upper) return;
    mate.minimum = *mate.value + *lower;
    mate.maximum = *mate.value + *upper;
  }
  // "part-1@assembly", "plane@part-1@assembly" or, for a part in a subassembly,
  // "sub-1@assembly/part-1@sub".
  static void AddComponent(std::string_view text,
                           std::vector<std::vector<std::string>>& components) {
    std::vector<std::string> path;
    while (true) {
      const auto slash = text.find('/');
      auto part = text.substr(0, slash);
      const auto owner = part.rfind('@');
      if (owner == part.npos) return;
      part = part.substr(0, owner);
      if (const auto feature = part.rfind('@'); feature != part.npos)
        part.remove_prefix(feature + 1);
      const auto dash = part.rfind('-');
      if (dash == part.npos || dash == 0 || dash + 1 == part.size() ||
          part.find_first_not_of("0123456789", dash + 1) != part.npos)
        return;
      path.emplace_back(part);
      if (slash == text.npos) break;
      text.remove_prefix(slash + 1);
    }
    if (std::find(components.begin(), components.end(), path) ==
        components.end())
      components.push_back(std::move(path));
  }

  Bytes data_;
  std::vector<String> strings_;
  std::vector<Declaration> declarations_;
  std::optional<uint32_t> first_number_;
  std::vector<Record> records_;
};
}  // namespace

Result<std::vector<Mate>> ParseMates(std::span<const uint8_t> stream) {
  return Reader(stream).Read();
}

Result<std::vector<Mate>> ReadMates(const ContainerInspection& inspection,
                                    int configuration_index) {
  using Return = Result<std::vector<Mate>>;
  const auto name =
      "Contents/Config-" + std::to_string(configuration_index) + "-MatesList";
  for (const auto& stream : inspection.streams) {
    if (stream.name != name || !stream.selected_as_primary) continue;
    if (stream.status != StreamDecodeStatus::kDecoded)
      return Return::Err("The list of mates cannot be decoded");
    return ParseMates(stream.decoded_data);
  }
  return Return::Err("The file has no list of mates for this configuration");
}

const char* ToString(MateType type) noexcept {
  switch (type) {
    case MateType::kUnknown:
      return "unknown";
    case MateType::kCoincident:
      return "coincident";
    case MateType::kConcentric:
      return "concentric";
    case MateType::kParallel:
      return "parallel";
    case MateType::kPerpendicular:
      return "perpendicular";
    case MateType::kTangent:
      return "tangent";
    case MateType::kDistance:
      return "distance";
    case MateType::kAngle:
      return "angle";
    case MateType::kSymmetric:
      return "symmetric";
    case MateType::kWidth:
      return "width";
    case MateType::kSlot:
      return "slot";
    case MateType::kPath:
      return "path";
    case MateType::kLock:
      return "lock";
    case MateType::kCoordinate:
      return "coordinate";
    case MateType::kInPlace:
      return "in_place";
  }
  return "unknown";
}
}  // namespace openswx
