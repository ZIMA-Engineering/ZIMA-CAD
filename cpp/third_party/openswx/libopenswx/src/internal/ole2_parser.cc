// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/ole2_parser.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "internal/byte_reader.h"
#include "internal/decompressor.h"

namespace openswx::internal {

namespace {

// ── OLE2 constants ──────────────────────────────────────────────────────────

constexpr uint8_t kOle2Magic[] = {0xD0, 0xCF, 0x11, 0xE0,
                                   0xA1, 0xB1, 0x1A, 0xE1};

// Special sector / directory-entry sentinel values.
constexpr uint32_t kFreeSect   = 0xFFFFFFFF;
constexpr uint32_t kEndOfChain = 0xFFFFFFFE;
constexpr uint32_t kFatSect    = 0xFFFFFFFD;
constexpr uint32_t kDifSect    = 0xFFFFFFFC;
constexpr uint32_t kNoEntry    = 0xFFFFFFFF;

// Directory entry object types.
constexpr uint8_t kTypeEmpty   = 0;
constexpr uint8_t kTypeStorage = 1;
constexpr uint8_t kTypeStream  = 2;
constexpr uint8_t kTypeRoot    = 5;

// Size of a directory entry (always 128 bytes).
constexpr std::size_t kDirEntrySize = 128;

// The CFB header structure is 512 bytes. It occupies a whole sector when
// sectors are larger, so sector 0 of a v4 file starts at offset 4096.
constexpr std::size_t kHeaderSize = 512;

// Limits path growth for damaged directories; real files nest a few levels.
constexpr std::size_t kMaxStorageDepth = 256;

// ── Data structures ──────────────────────────────────────────────────────────

struct OleHeader {
  uint32_t sector_size{512};
  uint32_t mini_sector_size{64};
  uint32_t mini_stream_cutoff{4096};
  uint32_t first_dir_sector{kEndOfChain};
  uint32_t first_mini_fat_sector{kEndOfChain};
  uint32_t first_difat_sector{kEndOfChain};
  std::array<uint32_t, 109> difat{};
};

struct DirEntry {
  std::string name;
  uint8_t type{kTypeEmpty};
  uint32_t left{kNoEntry};
  uint32_t right{kNoEntry};
  uint32_t child{kNoEntry};
  uint32_t start_sector{kEndOfChain};
  uint64_t size{0};
  uint64_t file_offset{0};  // of this directory entry
};

// ── OleReader ────────────────────────────────────────────────────────────────

class OleReader {
 public:
  OleReader(std::span<const uint8_t> data,
            ContainerInspection* inspection) noexcept
      : data_(data), inspection_(inspection) {}

  [[nodiscard]] bool Init();
  void PopulateStreams(StreamMap& out);

 private:
  [[nodiscard]] bool ParseHeader();
  [[nodiscard]] bool BuildFat();
  [[nodiscard]] bool BuildMiniFat();
  [[nodiscard]] bool ReadDirectory();
  [[nodiscard]] bool ReadMiniStream();

  // Read a chain of regular sectors starting at start_sector, up to size bytes.
  // Returns std::nullopt if the chain contains a cycle.
  [[nodiscard]] std::optional<std::vector<uint8_t>> ReadSectorChain(
      uint32_t start_sector, uint64_t max_size) const;

  // Read a chain of mini-sectors, up to size bytes.
  // Returns std::nullopt if the chain contains a cycle.
  [[nodiscard]] std::optional<std::vector<uint8_t>> ReadMiniSectorChain(
      uint32_t start_mini_sector, uint64_t size) const;

  // Return the stored data of a stream entry, or std::nullopt if it is damaged.
  [[nodiscard]] std::optional<std::vector<uint8_t>> ReadEntryData(
      const DirEntry& entry) const;

  // Read, decompress and store one stream. "__Zip" streams are only collected.
  void AddStream(const DirEntry& entry, const std::string& path,
                 StreamMap& out);

  // Store the collected "__Zip" streams that no "__ZLB" stream replaces.
  void AddZipStreams(StreamMap& out);

  // Adds a stream to the inspection. `stored` and `decoded` are null if they
  // could not be read.
  void Report(const DirEntry& entry, const std::string& name,
              const std::vector<uint8_t>* stored,
              const std::vector<uint8_t>* decoded);

  // Returns the bytes of sector N, shortened at the end of the file. Empty if
  // the sector starts outside the file.
  [[nodiscard]] std::span<const uint8_t> Sector(uint32_t sector) const noexcept {
    if (sector >= sector_count_) return {};
    const std::size_t offset =
        first_sector_offset_ +
        static_cast<std::size_t>(sector) * header_.sector_size;
    return data_.subspan(
        offset, std::min<std::size_t>(header_.sector_size,
                                      data_.size() - offset));
  }

  std::span<const uint8_t> data_;
  ContainerInspection* inspection_;
  OleHeader header_;
  std::vector<uint32_t> fat_;
  std::vector<uint32_t> mini_fat_;
  std::vector<DirEntry> dir_;
  std::vector<uint8_t> mini_stream_data_;
  std::size_t first_sector_offset_ = kHeaderSize;
  // Sectors in the file, including a truncated last one. No valid chain can
  // be longer.
  std::size_t sector_count_ = 0;
  // Stored stream bytes that may still be read. Streams never share sectors,
  // so a valid file cannot hold more stream data than its own size.
  std::size_t remaining_stream_bytes_ = 0;
  // Base names of "__ZLB" streams, including damaged ones.
  std::set<std::string> zlb_names_;
  // "__Zip" streams with their base names.
  std::vector<std::pair<const DirEntry*, std::string>> zip_streams_;
};

// ── OleReader::Init and helpers ──────────────────────────────────────────────

bool OleReader::ParseHeader() {
  if (data_.size() < kHeaderSize) return false;

  // Sector size: 2^(sector_size_shift).
  // Standard: 2^9=512 (v3) or 2^12=4096 (v4).
  // Very old SW files sometimes use 2^6=64; allow range 6..14.
  // MS-CFB spec: ss_shift at offset 30, mss_shift at offset 32.
  uint16_t ss_shift = static_cast<uint16_t>(data_[30]) |
                      (static_cast<uint16_t>(data_[31]) << 8);
  if (ss_shift < 6 || ss_shift > 14) return false;
  header_.sector_size = 1u << ss_shift;
  first_sector_offset_ =
      std::max<std::size_t>(kHeaderSize, header_.sector_size);
  if (data_.size() > first_sector_offset_) {
    sector_count_ =
        (data_.size() - first_sector_offset_ - 1) / header_.sector_size + 1;
  }
  remaining_stream_bytes_ = data_.size();

  uint16_t mss_shift = static_cast<uint16_t>(data_[32]) |
                       (static_cast<uint16_t>(data_[33]) << 8);
  header_.mini_sector_size = (mss_shift < 14) ? (1u << mss_shift) : 64;

  header_.mini_stream_cutoff = ReadU32LeAt(data_, 56);
  header_.first_dir_sector   = ReadU32LeAt(data_, 48);
  header_.first_mini_fat_sector = ReadU32LeAt(data_, 60);
  header_.first_difat_sector = ReadU32LeAt(data_, 68);

  for (int i = 0; i < 109; ++i)
    header_.difat[i] = ReadU32LeAt(data_, 76 + i * 4);

  return true;
}

bool OleReader::BuildFat() {
  const std::size_t entries_per_sector = header_.sector_size / 4;
  // Entries for sectors beyond the end of the file are never used.
  const std::size_t max_fat_sectors = sector_count_ / entries_per_sector + 1;

  // Collect FAT sector indices from header DIFAT and any chained DIFAT sectors.
  std::vector<uint32_t> fat_sectors;
  for (uint32_t s : header_.difat) {
    if (s == kFreeSect || s == kEndOfChain || s == kFatSect) break;
    fat_sectors.push_back(s);
  }

  uint32_t difat_sec = header_.first_difat_sector;
  std::size_t steps = 0;
  while (difat_sec != kEndOfChain && difat_sec != kFreeSect &&
         fat_sectors.size() < max_fat_sectors) {
    const auto sector = Sector(difat_sec);
    if (sector.empty()) break;
    if (++steps > sector_count_) return false;  // cycle
    for (std::size_t i = 0; i + 1 < entries_per_sector; ++i) {
      uint32_t s = ReadU32LeAt(sector, i * 4);
      if (s == kFreeSect || s == kEndOfChain || s == kFatSect) break;
      fat_sectors.push_back(s);
    }
    // Last entry in the DIFAT sector is the next DIFAT sector.
    difat_sec = ReadU32LeAt(sector, (entries_per_sector - 1) * 4);
  }
  if (fat_sectors.size() > max_fat_sectors) fat_sectors.resize(max_fat_sectors);

  // Read FAT entries from each FAT sector.
  fat_.clear();
  fat_.reserve(fat_sectors.size() * entries_per_sector);
  for (uint32_t fs : fat_sectors) {
    const auto sector = Sector(fs);
    for (std::size_t i = 0; i < entries_per_sector; ++i)
      fat_.push_back(ReadU32LeAt(sector, i * 4));
  }

  return !fat_.empty();
}

bool OleReader::BuildMiniFat() {
  uint32_t sec = header_.first_mini_fat_sector;
  const std::size_t entries_per_sector = header_.sector_size / 4;

  std::size_t steps = 0;
  while (sec != kEndOfChain && sec != kFreeSect) {
    const auto sector = Sector(sec);
    if (sector.empty()) break;
    if (++steps > sector_count_) return false;  // cycle
    for (std::size_t i = 0; i < entries_per_sector; ++i)
      mini_fat_.push_back(ReadU32LeAt(sector, i * 4));
    if (sec >= fat_.size()) break;
    sec = fat_[sec];
  }
  return true;
}

bool OleReader::ReadDirectory() {
  // Read all directory sectors into a flat byte buffer.
  const auto chain = ReadSectorChain(header_.first_dir_sector,
                                     UINT64_MAX);  // read until chain ends
  if (!chain) return false;
  const std::vector<uint8_t>& dir_data = *chain;

  std::size_t entry_count = dir_data.size() / kDirEntrySize;
  dir_.resize(entry_count);

  // Sector of the current entry, and its position in the directory.
  uint32_t sector = header_.first_dir_sector;
  std::size_t sector_position = 0;

  for (std::size_t i = 0; i < entry_count; ++i) {
    const uint8_t* e = dir_data.data() + i * kDirEntrySize;
    DirEntry& de = dir_[i];
    while (i * kDirEntrySize >= sector_position + header_.sector_size &&
           sector < fat_.size()) {
      sector = fat_[sector];
      sector_position += header_.sector_size;
    }
    de.file_offset = first_sector_offset_ +
                     static_cast<uint64_t>(sector) * header_.sector_size +
                     (i * kDirEntrySize - sector_position);

    // Name: UTF-16LE, up to 64 bytes (32 code units).
    uint16_t name_bytes = static_cast<uint16_t>(e[64]) |
                          (static_cast<uint16_t>(e[65]) << 8);
    if (name_bytes > 64) name_bytes = 64;
    uint16_t name_units = (name_bytes >= 2) ? (name_bytes / 2 - 1) : 0;

    for (uint16_t j = 0; j < name_units; ++j) {
      uint16_t cp = static_cast<uint16_t>(e[j * 2]) |
                    (static_cast<uint16_t>(e[j * 2 + 1]) << 8);
      if (cp == 0) break;
      // Convert BMP code points to UTF-8.
      if (cp < 0x80) {
        de.name += static_cast<char>(cp);
      } else if (cp < 0x800) {
        de.name += static_cast<char>(0xC0 | (cp >> 6));
        de.name += static_cast<char>(0x80 | (cp & 0x3F));
      } else {
        de.name += static_cast<char>(0xE0 | (cp >> 12));
        de.name += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        de.name += static_cast<char>(0x80 | (cp & 0x3F));
      }
    }

    de.type  = e[66];
    de.left  = ReadU32LeAt({e, kDirEntrySize}, 68);
    de.right = ReadU32LeAt({e, kDirEntrySize}, 72);
    de.child = ReadU32LeAt({e, kDirEntrySize}, 76);
    de.start_sector = ReadU32LeAt({e, kDirEntrySize}, 116);
    de.size = ReadU32LeAt({e, kDirEntrySize}, 120);
    // The upper half is only defined for v4; v3 writers may leave garbage.
    if (header_.sector_size >= 4096) {
      de.size |= static_cast<uint64_t>(ReadU32LeAt({e, kDirEntrySize}, 124))
                 << 32;
    }
  }

  return !dir_.empty();
}

bool OleReader::ReadMiniStream() {
  // The root entry (index 0) contains the mini-stream container.
  // Very old SW OLE2 files sometimes store the root entry with type=storage(1)
  // instead of the spec-mandated type=root(5).  Accept both.
  if (dir_.empty()) return false;
  if (dir_[0].type != kTypeRoot && dir_[0].type != kTypeStorage) return false;
  auto mini_stream = ReadSectorChain(dir_[0].start_sector, dir_[0].size);
  if (!mini_stream) return false;
  mini_stream_data_ = std::move(*mini_stream);
  return true;
}

bool OleReader::Init() {
  return ParseHeader() && BuildFat() && BuildMiniFat() &&
         ReadDirectory() && ReadMiniStream();
}

// ── Sector chain readers ─────────────────────────────────────────────────────

std::optional<std::vector<uint8_t>> OleReader::ReadSectorChain(
    uint32_t start_sector, uint64_t max_size) const {
  std::vector<uint8_t> result;

  uint32_t sec = start_sector;
  std::size_t steps = 0;
  while (sec != kEndOfChain && sec != kFreeSect && sec != kFatSect &&
         result.size() < max_size) {
    auto sector = Sector(sec);
    if (sector.empty()) break;
    if (++steps > sector_count_) return std::nullopt;  // cycle

    const uint64_t wanted = max_size - result.size();
    if (sector.size() > wanted)
      sector = sector.first(static_cast<std::size_t>(wanted));
    result.insert(result.end(), sector.begin(), sector.end());

    if (sec >= fat_.size()) break;
    sec = fat_[sec];
  }

  return result;
}

std::optional<std::vector<uint8_t>> OleReader::ReadMiniSectorChain(
    uint32_t start_mini_sector, uint64_t size) const {
  std::vector<uint8_t> result;
  const std::span<const uint8_t> container(mini_stream_data_);
  const std::size_t mini_sector_count =
      container.size() / header_.mini_sector_size + 1;

  uint32_t ms = start_mini_sector;
  std::size_t steps = 0;
  while (ms != kEndOfChain && ms != kFreeSect && result.size() < size) {
    if (ms >= mini_sector_count) break;
    const std::size_t off =
        static_cast<std::size_t>(ms) * header_.mini_sector_size;
    if (off >= container.size()) break;
    if (++steps > mini_sector_count) return std::nullopt;  // cycle

    const std::size_t to_read = static_cast<std::size_t>(std::min<uint64_t>(
        std::min<std::size_t>(header_.mini_sector_size, container.size() - off),
        size - result.size()));
    const auto sector = container.subspan(off, to_read);
    result.insert(result.end(), sector.begin(), sector.end());

    if (ms >= mini_fat_.size()) break;
    ms = mini_fat_[ms];
  }

  return result;
}

std::optional<std::vector<uint8_t>> OleReader::ReadEntryData(
    const DirEntry& entry) const {
  // Do not start copying a stream that cannot fit in the remaining budget.
  if (entry.size > remaining_stream_bytes_) return std::nullopt;
  if (entry.size < header_.mini_stream_cutoff)
    return ReadMiniSectorChain(entry.start_sector, entry.size);
  return ReadSectorChain(entry.start_sector, entry.size);
}

// ── Directory traversal ──────────────────────────────────────────────────────

void OleReader::Report(const DirEntry& entry, const std::string& name,
                       const std::vector<uint8_t>* stored,
                       const std::vector<uint8_t>* decoded) {
  if (inspection_ == nullptr) return;
  StreamInfo info;
  info.marker_offset = entry.file_offset;
  info.record_size = entry.size;
  info.compressed_size = static_cast<uint32_t>(entry.size);
  info.encoded_name_size = static_cast<uint32_t>(entry.name.size());
  info.name = name;
  if (stored == nullptr || stored->size() < entry.size) {
    info.status = StreamDecodeStatus::kTruncatedPayload;
  } else if (decoded == nullptr) {
    info.status = StreamDecodeStatus::kDecompressionFailed;
  } else {
    info.status = decoded->empty() ? StreamDecodeStatus::kEmpty
                                   : StreamDecodeStatus::kDecoded;
    info.decoded_size = decoded->size();
    info.uncompressed_size = static_cast<uint32_t>(decoded->size());
    info.size_matches = true;
    info.selected_as_primary = true;
  }
  inspection_->streams.push_back(std::move(info));
}

void OleReader::AddStream(const DirEntry& entry, const std::string& path,
                          StreamMap& out) {
  static constexpr std::string_view kZipSuffix = "__Zip";  // PKWARE implode
  static constexpr std::string_view kZlbSuffix = "__ZLB";  // 24-byte header

  if (out.contains(path)) return;
  // Both suffixes have the same length.
  std::string base_name;
  if (path.size() > kZipSuffix.size())
    base_name = path.substr(0, path.size() - kZipSuffix.size());
  if (!base_name.empty() && path.ends_with(kZipSuffix)) {
    zip_streams_.emplace_back(&entry, std::move(base_name));
    return;
  }
  const bool is_zlb = !base_name.empty() && path.ends_with(kZlbSuffix);
  if (is_zlb) zlb_names_.insert(base_name);

  auto raw = ReadEntryData(entry);
  if (!raw) {
    Report(entry, is_zlb ? base_name : path, nullptr, nullptr);
    return;
  }
  remaining_stream_bytes_ -= raw->size();
  if (!is_zlb) {
    Report(entry, path, &*raw, &*raw);
    out.emplace(path, std::move(*raw));
    return;
  }
  if (out.contains(base_name)) return;
  auto decompressed = InflateZlb(*raw);
  Report(entry, base_name, &*raw, decompressed ? &*decompressed : nullptr);
  if (decompressed) out.emplace(std::move(base_name), std::move(*decompressed));
}

void OleReader::AddZipStreams(StreamMap& out) {
  for (const auto& [entry, name] : zip_streams_) {
    if (zlb_names_.contains(name) || out.contains(name)) continue;
    const auto raw = ReadEntryData(*entry);
    if (!raw) {
      Report(*entry, name, nullptr, nullptr);
      continue;
    }
    remaining_stream_bytes_ -= raw->size();
    auto data = Explode(*raw);
    Report(*entry, name, &*raw, data ? &*data : nullptr);
    if (data) out.emplace(name, std::move(*data));
  }
}

void OleReader::PopulateStreams(StreamMap& out) {
  if (dir_.empty()) return;

  // In-order traversal of the red-black sibling trees, descending into each
  // storage when it is reached. The explicit stack keeps damaged, degenerate
  // trees from exhausting the call stack; `seen` breaks cycles.
  struct Pending {
    uint32_t node_idx;
    std::string parent_path;
    std::size_t depth;
    bool left_done;
  };
  std::vector<bool> seen(dir_.size(), false);
  seen[0] = true;  // Root entry: the virtual root storage.
  std::vector<Pending> stack;
  const auto push = [&](uint32_t idx, const std::string& parent_path,
                        std::size_t depth) {
    if (idx == kNoEntry || idx >= dir_.size() || seen[idx]) return;
    if (dir_[idx].type == kTypeEmpty) return;
    seen[idx] = true;
    stack.push_back({idx, parent_path, depth, false});
  };

  push(dir_[0].child, "", 0);
  while (!stack.empty()) {
    if (!stack.back().left_done) {
      stack.back().left_done = true;
      const Pending& top = stack.back();
      // Copy: push() may reallocate the stack.
      const std::string parent_path = top.parent_path;
      push(dir_[top.node_idx].left, parent_path, top.depth);
      continue;
    }

    const Pending item = std::move(stack.back());
    stack.pop_back();
    const DirEntry& node = dir_[item.node_idx];
    // Pushed first so that it is visited after the children below.
    push(node.right, item.parent_path, item.depth);

    // OLE property set names start with \x05, e.g. "\x05SummaryInformation".
    std::string_view name = node.name;
    if (name.starts_with('\x05')) name.remove_prefix(1);
    // Skip other entries with control characters (OLE2 metadata).
    if (std::any_of(name.begin(), name.end(), [](char c) {
          return static_cast<unsigned char>(c) < 0x20;
        }))
      continue;

    std::string path = item.parent_path;
    if (!path.empty()) path += '/';
    path += name;
    if (node.type == kTypeStream) {
      AddStream(node, path, out);
    } else if (node.type == kTypeStorage && item.depth < kMaxStorageDepth) {
      push(node.child, path, item.depth + 1);
    }
  }
  AddZipStreams(out);
}

}  // namespace

// ── Public API ───────────────────────────────────────────────────────────────

bool IsOle2(std::span<const uint8_t> data) noexcept {
  if (data.size() < 8) return false;
  for (int i = 0; i < 8; ++i)
    if (data[i] != kOle2Magic[i]) return false;
  return true;
}

bool ParseOle2Format(std::span<const uint8_t> data, StreamMap& streams,
                     ContainerInspection* inspection) {
  OleReader reader(data, inspection);
  if (!reader.Init()) return false;
  reader.PopulateStreams(streams);
  return true;
}

}  // namespace openswx::internal
