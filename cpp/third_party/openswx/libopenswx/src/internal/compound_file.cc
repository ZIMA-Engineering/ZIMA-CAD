// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/compound_file.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

namespace openswx::internal {

namespace {

using Bytes = std::span<const uint8_t>;

constexpr std::array<uint8_t, 8> kMagic = {0xD0, 0xCF, 0x11, 0xE0,
                                           0xA1, 0xB1, 0x1A, 0xE1};
constexpr uint32_t kMaxSector = 0xFFFFFFFA;
constexpr uint32_t kDifatSector = 0xFFFFFFFC;
constexpr uint32_t kFatSector = 0xFFFFFFFD;
constexpr uint32_t kEndOfChain = 0xFFFFFFFE;
constexpr uint32_t kFree = 0xFFFFFFFF;  // also marks a missing directory entry
constexpr std::size_t kHeaderSize = 512;
constexpr std::size_t kHeaderDifat = 109;
constexpr std::size_t kSectorSize = 512;
constexpr std::size_t kMiniSectorSize = 64;
constexpr std::size_t kMiniCutoff = 4096;
constexpr std::size_t kEntrySize = 128;
constexpr std::size_t kMaxNameUnits = 31;
constexpr int kMaxDepth = 64;
constexpr uint8_t kStorage = 1;
constexpr uint8_t kStream = 2;
constexpr uint8_t kRoot = 5;

uint32_t ReadLe(Bytes data, std::size_t offset, std::size_t size) {
  uint32_t value = 0;
  for (std::size_t i = 0; i < size; ++i)
    value |= static_cast<uint32_t>(data[offset + i]) << (8 * i);
  return value;
}

void WriteLe(std::vector<uint8_t>& data, std::size_t offset, std::size_t value,
             std::size_t size) {
  for (std::size_t i = 0; i < size; ++i)
    data[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}

std::size_t CountUnits(std::size_t size, std::size_t unit) {
  return size / unit + (size % unit != 0);
}

class Reader {
 public:
  explicit Reader(Bytes data) : data_(data), budget_(data.size()) {}

  std::optional<CompoundEntry> Read() {
    if (data_.size() < kHeaderSize ||
        !std::equal(kMagic.begin(), kMagic.end(), data_.begin()))
      return std::nullopt;
    const uint32_t version = ReadLe(data_, 26, 2);
    const uint32_t shift = ReadLe(data_, 30, 2);
    if (!((version == 3 && shift == 9) || (version == 4 && shift == 12)) ||
        ReadLe(data_, 32, 2) != 6 || ReadLe(data_, 56, 4) != kMiniCutoff)
      return std::nullopt;
    sector_size_ = std::size_t{1} << shift;
    if (data_.size() % sector_size_ != 0) return std::nullopt;
    sector_count_ = data_.size() / sector_size_ - 1;

    if (!ReadFat()) return std::nullopt;
    const auto directory = ReadChain(ReadLe(data_, 48, 4));
    if (!directory || directory->empty()) return std::nullopt;
    directory_ = std::move(*directory);
    const auto mini_fat = ReadChain(ReadLe(data_, 60, 4));
    if (!mini_fat) return std::nullopt;
    for (std::size_t i = 0; i < mini_fat->size(); i += 4)
      mini_fat_.push_back(ReadLe(*mini_fat, i, 4));

    const Bytes root = Entry(0);
    if (root[66] != kRoot) return std::nullopt;
    auto mini_stream = ReadChain(ReadLe(root, 116, 4));
    const std::size_t mini_size = ReadLe(root, 120, 4);
    if (!mini_stream || mini_stream->size() < mini_size) return std::nullopt;
    mini_stream->resize(mini_size);
    mini_stream_ = std::move(*mini_stream);

    seen_.assign(directory_.size() / kEntrySize, false);
    seen_[0] = true;
    return ReadEntry(0, 0);
  }

 private:
  Bytes Sector(uint32_t sector) const {
    return data_.subspan((sector + std::size_t{1}) * sector_size_,
                         sector_size_);
  }

  Bytes Entry(std::size_t index) const {
    return Bytes(directory_).subspan(index * kEntrySize, kEntrySize);
  }

  bool ReadFat() {
    std::vector<uint32_t> sectors;
    const auto add = [&](Bytes list) {
      for (std::size_t i = 0; i < list.size(); i += 4)
        if (const uint32_t sector = ReadLe(list, i, 4); sector != kFree)
          sectors.push_back(sector);
    };
    add(data_.subspan(76, 4 * kHeaderDifat));
    uint32_t next = ReadLe(data_, 68, 4);
    for (std::size_t steps = 0; next != kEndOfChain && next != kFree; ++steps) {
      if (next >= sector_count_ || steps >= sector_count_) return false;
      const Bytes list = Sector(next);
      add(list.first(sector_size_ - 4));
      next = ReadLe(list, sector_size_ - 4, 4);
    }
    if (sectors.size() != ReadLe(data_, 44, 4) ||
        sectors.size() > sector_count_)
      return false;
    for (const uint32_t sector : sectors) {
      if (sector >= sector_count_) return false;
      const Bytes entries = Sector(sector);
      for (std::size_t i = 0; i < entries.size(); i += 4)
        fat_.push_back(ReadLe(entries, i, 4));
    }
    return true;
  }

  // Reads all sectors of a chain.
  std::optional<std::vector<uint8_t>> ReadChain(uint32_t sector) const {
    std::vector<uint8_t> out;
    for (std::size_t steps = 0; sector != kEndOfChain; ++steps) {
      if (sector >= sector_count_ || sector >= fat_.size() ||
          steps >= sector_count_)
        return std::nullopt;
      const Bytes bytes = Sector(sector);
      out.insert(out.end(), bytes.begin(), bytes.end());
      sector = fat_[sector];
    }
    return out;
  }

  std::optional<std::vector<uint8_t>> ReadStream(uint32_t sector,
                                                 std::size_t size) {
    // Streams do not share sectors. This limits the size of the result.
    if (size > budget_) return std::nullopt;
    budget_ -= size;
    if (size == 0) return std::vector<uint8_t>();
    if (size >= kMiniCutoff) {
      auto out = ReadChain(sector);
      if (!out || CountUnits(size, sector_size_) * sector_size_ != out->size())
        return std::nullopt;
      out->resize(size);
      return out;
    }
    std::vector<uint8_t> out;
    while (out.size() < size) {
      const std::size_t offset = sector * kMiniSectorSize;
      const std::size_t count = std::min(kMiniSectorSize, size - out.size());
      if (sector >= mini_fat_.size() || offset > mini_stream_.size() ||
          mini_stream_.size() - offset < count)
        return std::nullopt;
      const auto begin =
          mini_stream_.begin() + static_cast<std::ptrdiff_t>(offset);
      out.insert(out.end(), begin, begin + static_cast<std::ptrdiff_t>(count));
      sector = mini_fat_[sector];
    }
    if (sector != kEndOfChain) return std::nullopt;
    return out;
  }

  std::optional<CompoundEntry> ReadEntry(uint32_t index, int depth) {
    const Bytes raw = Entry(index);
    CompoundEntry entry;
    const uint8_t type = raw[66];
    entry.is_storage = type != kStream;
    std::copy_n(raw.begin() + 80, 16, entry.class_id.begin());
    std::copy_n(raw.begin() + 96, 4, entry.state_bits.begin());
    std::copy_n(raw.begin() + 100, 16, entry.times.begin());
    if (index != 0) {
      const std::size_t name_size = ReadLe(raw, 64, 2);
      if ((type != kStorage && type != kStream) || name_size % 2 != 0 ||
          name_size < 4 || name_size > 2 * (kMaxNameUnits + 1))
        return std::nullopt;
      for (std::size_t i = 0; i + 2 < name_size; i += 2)
        entry.name += static_cast<char16_t>(ReadLe(raw, i, 2));
      if (entry.name.find_first_of(std::u16string_view(u"\0/\\:!", 5)) !=
          std::u16string::npos)
        return std::nullopt;
    }
    if (!entry.is_storage) {
      // The upper half of the size is undefined in version 3.
      if (sector_size_ > kSectorSize && ReadLe(raw, 124, 4) != 0)
        return std::nullopt;
      auto data = ReadStream(ReadLe(raw, 116, 4), ReadLe(raw, 120, 4));
      if (!data) return std::nullopt;
      entry.data = std::move(*data);
      return entry;
    }
    if (depth > kMaxDepth) return std::nullopt;

    // Walk through the binary tree of children in order.
    std::vector<uint32_t> path;
    uint32_t node = ReadLe(raw, 76, 4);
    while (node != kFree || !path.empty()) {
      while (node != kFree) {
        if (node >= seen_.size() || seen_[node]) return std::nullopt;
        seen_[node] = true;
        path.push_back(node);
        node = ReadLe(Entry(node), 68, 4);
      }
      auto child = ReadEntry(path.back(), depth + 1);
      if (!child) return std::nullopt;
      entry.children.push_back(std::move(*child));
      node = ReadLe(Entry(path.back()), 72, 4);
      path.pop_back();
    }
    return entry;
  }

  Bytes data_;
  std::size_t budget_;
  std::size_t sector_size_{};
  std::size_t sector_count_{};
  std::vector<uint32_t> fat_;
  std::vector<uint32_t> mini_fat_;
  std::vector<uint8_t> directory_;
  std::vector<uint8_t> mini_stream_;
  std::vector<bool> seen_;
};

class Writer {
 public:
  std::optional<std::vector<uint8_t>> Write(const CompoundEntry& root) {
    out_.resize(kHeaderSize);
    AddEntry(root);
    if (!fits_) return std::nullopt;

    // The mini stream belongs to the root entry.
    WriteLe(directory_, 116, AddChain(mini_stream_), 4);
    WriteLe(directory_, 120, mini_stream_.size(), 4);
    std::vector<uint8_t> mini_fat;
    for (const uint32_t next : mini_fat_) AppendLe(mini_fat, next);
    mini_fat.resize(CountUnits(mini_fat.size(), kSectorSize) * kSectorSize,
                    0xFF);
    const uint32_t mini_fat_start = AddChain(mini_fat);
    while (directory_.size() % kSectorSize != 0) AddFreeEntry();
    const uint32_t directory_start = AddChain(directory_);

    // The FAT also covers its own sectors and those of the DIFAT.
    constexpr std::size_t kPerSector = kSectorSize / 4;
    const std::size_t used = fat_.size();
    std::size_t fat_count = 0;
    std::size_t difat_count = 0;
    while (fat_count * kPerSector < used + fat_count + difat_count) {
      ++fat_count;
      if (fat_count > kHeaderDifat)
        difat_count = CountUnits(fat_count - kHeaderDifat, kPerSector - 1);
    }
    fat_.insert(fat_.end(), fat_count, kFatSector);
    fat_.insert(fat_.end(), difat_count, kDifatSector);
    fat_.resize(fat_count * kPerSector, kFree);
    for (const uint32_t next : fat_) AppendLe(out_, next);
    std::size_t fat_index = std::min(fat_count, kHeaderDifat);
    for (std::size_t i = 0; i < difat_count; ++i) {
      for (std::size_t k = 0; k + 1 < kPerSector; ++k, ++fat_index)
        AppendLe(out_, fat_index < fat_count ? used + fat_index : kFree);
      AppendLe(out_,
               i + 1 < difat_count ? used + fat_count + i + 1 : kEndOfChain);
    }
    if (out_.size() > 0x7FFFFFFF) return std::nullopt;

    std::copy(kMagic.begin(), kMagic.end(), out_.begin());
    WriteLe(out_, 24, 0x3E, 2);  // minor version
    WriteLe(out_, 26, 3, 2);
    WriteLe(out_, 28, 0xFFFE, 2);  // little endian
    WriteLe(out_, 30, 9, 2);
    WriteLe(out_, 32, 6, 2);
    WriteLe(out_, 44, fat_count, 4);
    WriteLe(out_, 48, directory_start, 4);
    WriteLe(out_, 56, kMiniCutoff, 4);
    WriteLe(out_, 60, mini_fat_start, 4);
    WriteLe(out_, 64, mini_fat.size() / kSectorSize, 4);
    WriteLe(out_, 68, difat_count ? used + fat_count : kEndOfChain, 4);
    WriteLe(out_, 72, difat_count, 4);
    for (std::size_t i = 0; i < kHeaderDifat; ++i)
      WriteLe(out_, 76 + 4 * i, i < fat_count ? used + i : kFree, 4);
    return std::move(out_);
  }

 private:
  static void AppendLe(std::vector<uint8_t>& out, std::size_t value) {
    out.resize(out.size() + 4);
    WriteLe(out, out.size() - 4, value, 4);
  }

  // Appends data in new sectors and returns the first one.
  uint32_t AddChain(Bytes data) {
    if (data.empty()) return kEndOfChain;
    if (data.size() > 0x7FFFFFFF - out_.size()) {
      fits_ = false;
      return kEndOfChain;
    }
    const auto first = static_cast<uint32_t>(fat_.size());
    const std::size_t count = CountUnits(data.size(), kSectorSize);
    out_.insert(out_.end(), data.begin(), data.end());
    out_.resize((first + count + 1) * kSectorSize);
    for (std::size_t i = 1; i < count; ++i)
      fat_.push_back(static_cast<uint32_t>(first + i));
    fat_.push_back(kEndOfChain);
    return first;
  }

  uint32_t AddMiniChain(Bytes data) {
    if (data.empty()) return kEndOfChain;
    const auto first = static_cast<uint32_t>(mini_fat_.size());
    const std::size_t count = CountUnits(data.size(), kMiniSectorSize);
    mini_stream_.insert(mini_stream_.end(), data.begin(), data.end());
    mini_stream_.resize((first + count) * kMiniSectorSize);
    for (std::size_t i = 1; i < count; ++i)
      mini_fat_.push_back(static_cast<uint32_t>(first + i));
    mini_fat_.push_back(kEndOfChain);
    return first;
  }

  std::size_t AddFreeEntry() {
    const std::size_t offset = directory_.size();
    directory_.resize(offset + kEntrySize);
    std::fill_n(directory_.begin() + static_cast<std::ptrdiff_t>(offset) + 68,
                12, uint8_t{0xFF});
    return offset;
  }

  // Adds an entry with its descendants. Returns its index.
  uint32_t AddEntry(const CompoundEntry& entry) {
    const std::size_t offset = AddFreeEntry();
    const bool is_root = offset == 0;
    const std::u16string_view name =
        is_root ? std::u16string_view(u"Root Entry") : entry.name;
    for (std::size_t i = 0; i < name.size(); ++i)
      WriteLe(directory_, offset + 2 * i, name[i], 2);
    WriteLe(directory_, offset + 64, 2 * (name.size() + 1), 2);
    directory_[offset + 66] = is_root            ? kRoot
                              : entry.is_storage ? kStorage
                                                 : kStream;
    directory_[offset + 67] = 1;  // black
    const auto copy = [&](const auto& bytes, std::size_t position) {
      std::copy(
          bytes.begin(), bytes.end(),
          directory_.begin() + static_cast<std::ptrdiff_t>(offset + position));
    };
    copy(entry.class_id, 80);
    copy(entry.state_bits, 96);
    copy(entry.times, 100);
    if (entry.is_storage) {
      std::vector<uint32_t> children;
      for (const CompoundEntry& child : entry.children)
        children.push_back(AddEntry(child));
      int height = 0;
      while (children.size() >> (height + 1)) ++height;
      WriteLe(directory_, offset + 76, LinkTree(children, 0, height), 4);
    } else {
      const uint32_t start = entry.data.size() < kMiniCutoff
                                 ? AddMiniChain(entry.data)
                                 : AddChain(entry.data);
      WriteLe(directory_, offset + 116, start, 4);
      WriteLe(directory_, offset + 120, entry.data.size(), 4);
    }
    return static_cast<uint32_t>(offset / kEntrySize);
  }

  // Links siblings as a balanced tree and returns its root. Only the lowest
  // level is red, which makes it a valid red-black tree.
  uint32_t LinkTree(std::span<const uint32_t> entries, int level, int height) {
    if (entries.empty()) return kFree;
    const std::size_t middle = entries.size() / 2;
    const std::size_t offset = entries[middle] * kEntrySize;
    if (level > 0 && level == height) directory_[offset + 67] = 0;
    WriteLe(directory_, offset + 68,
            LinkTree(entries.first(middle), level + 1, height), 4);
    WriteLe(directory_, offset + 72,
            LinkTree(entries.subspan(middle + 1), level + 1, height), 4);
    return entries[middle];
  }

  std::vector<uint8_t> out_;
  std::vector<uint32_t> fat_;
  std::vector<uint32_t> mini_fat_;
  std::vector<uint8_t> mini_stream_;
  std::vector<uint8_t> directory_;
  bool fits_ = true;
};

char16_t ToUpper(char16_t c) {
  if ((c >= u'a' && c <= u'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7))
    return static_cast<char16_t>(c - 0x20);
  return c == 0xFF ? char16_t{0x178} : c;
}

}  // namespace

std::optional<CompoundEntry> ReadCompoundFile(std::span<const uint8_t> data) {
  return Reader(data).Read();
}

std::optional<std::vector<uint8_t>> WriteCompoundFile(
    const CompoundEntry& root) {
  return Writer().Write(root);
}

int CompareCompoundNames(std::u16string_view a, std::u16string_view b) {
  if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
  for (std::size_t i = 0; i < a.size(); ++i)
    if (ToUpper(a[i]) != ToUpper(b[i]))
      return ToUpper(a[i]) < ToUpper(b[i]) ? -1 : 1;
  return 0;
}

}  // namespace openswx::internal
