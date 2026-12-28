// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/container_editor.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <optional>
#include <set>
#include <utility>

#include "internal/decompressor.h"
#include "internal/file_writer.h"
#include "internal/modern_parser.h"
#include "internal/ole2_parser.h"
#include "internal/rol_codec.h"

namespace openswx {

// Modern files are ZIP archives behind an 8-byte header, with file-specific
// signatures and encoded names:
//
//   header | local records | central directory | end record | trailer
//
// SolidWorks scatters decoy records and random bytes between the local records,
// behind the last real directory entry and behind the end record. Real records
// are those reachable from the one end record whose directory range ends right
// before it. Everything else is copied unchanged.
//
// All offsets in the file are relative to the end of the 8-byte header.

namespace {

using Bytes = std::span<const uint8_t>;

constexpr std::size_t kFileHeaderSize = 8;
constexpr std::size_t kLocalHeaderSize = 30;
constexpr std::size_t kCentralHeaderSize = 46;
constexpr std::size_t kEndRecordSize = 22;
constexpr std::size_t kMaxNameSize = 499;
// Limits of the readers in this library.
constexpr std::size_t kMaxCompressedSize = 64u * 1024 * 1024;
constexpr std::size_t kMaxContentsSize = 128u * 1024 * 1024;

// Version 20, deflate at the fastest level, compression method 8.
constexpr std::array<uint8_t, 6> kMarker = {0x14, 0x00, 0x06, 0x00, 0x08, 0x00};

uint32_t ReadLe(Bytes data, std::size_t offset, std::size_t size) {
  uint32_t value = 0;
  for (std::size_t i = 0; i < size; ++i)
    value |= static_cast<uint32_t>(data[offset + i]) << (8 * i);
  return value;
}

void WriteLe(std::vector<uint8_t>& data, std::size_t offset, uint32_t value,
             std::size_t size) {
  for (std::size_t i = 0; i < size; ++i)
    data[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}

void Append(std::vector<uint8_t>& out, Bytes bytes) {
  out.insert(out.end(), bytes.begin(), bytes.end());
}

bool HasMarker(Bytes data, std::size_t offset) {
  return std::equal(kMarker.begin(), kMarker.end(), data.begin() + offset);
}

struct Member {
  std::string name;
  // Range of the local record in the original file; empty for added streams.
  std::size_t begin = 0;
  std::size_t end = 0;
  bool removed = false;
  std::vector<uint8_t> central;  // directory entry
  std::vector<uint8_t> record;   // new local record of an edited stream
};

struct Layout {
  std::vector<Member> members;
  std::size_t directory_begin = 0;
  std::size_t entries_end = 0;  // end of the last real directory entry
  std::size_t end_record = 0;
};

// Follows the end record at the given offset. Returns std::nullopt if it is a
// decoy or if the directory and the local records do not agree.
std::optional<Layout> ReadLayout(Bytes data, std::size_t end_record) {
  const uint32_t count = ReadLe(data, end_record + 8, 2);
  if (count == 0 || ReadLe(data, end_record + 10, 2) != count ||
      ReadLe(data, end_record + 4, 4) != 0 ||
      ReadLe(data, end_record + 20, 2) != 0)
    return std::nullopt;
  const uint64_t size = ReadLe(data, end_record + 12, 4);
  const uint64_t offset = ReadLe(data, end_record + 16, 4);
  if (kFileHeaderSize + offset + size != end_record) return std::nullopt;

  Layout layout;
  layout.end_record = end_record;
  layout.directory_begin = kFileHeaderSize + static_cast<std::size_t>(offset);
  std::size_t entry = layout.directory_begin;
  std::size_t previous_end = kFileHeaderSize;
  std::set<std::string> names;
  for (uint32_t i = 0; i < count; ++i) {
    if (end_record - entry < kCentralHeaderSize || !HasMarker(data, entry + 6))
      return std::nullopt;
    const std::size_t name_size = ReadLe(data, entry + 28, 2);
    // Extra fields and comments do not occur.
    if (name_size == 0 || ReadLe(data, entry + 30, 4) != 0 ||
        end_record - entry - kCentralHeaderSize < name_size)
      return std::nullopt;

    Member member;
    member.begin = kFileHeaderSize + std::size_t{ReadLe(data, entry + 42, 4)};
    if (member.begin < previous_end ||
        member.begin > layout.directory_begin ||
        layout.directory_begin - member.begin < kLocalHeaderSize + name_size)
      return std::nullopt;
    const std::size_t payload = member.begin + kLocalHeaderSize + name_size;
    const std::size_t payload_size = ReadLe(data, entry + 20, 4);
    if (layout.directory_begin - payload < payload_size) return std::nullopt;
    // Both headers share all fields from the marker to the extra field size.
    const auto fields = data.subspan(entry + 6, 26);
    const auto name = data.subspan(entry + kCentralHeaderSize, name_size);
    if (!std::equal(fields.begin(), fields.end(),
                    data.begin() + member.begin + 4) ||
        !std::equal(name.begin(), name.end(),
                    data.begin() + member.begin + kLocalHeaderSize))
      return std::nullopt;

    member.end = payload + payload_size;
    member.name = internal::RolDecode(name, data[7]);
    if (!names.insert(member.name).second) return std::nullopt;
    const std::size_t next = entry + kCentralHeaderSize + name_size;
    member.central.assign(data.begin() + entry, data.begin() + next);
    previous_end = member.end;
    entry = next;
    layout.members.push_back(std::move(member));
  }
  layout.entries_end = entry;
  return layout;
}

struct Compressed {
  std::vector<uint8_t> data;
  bool is_text = false;
};

// SolidWorks uses the fastest level. With the same settings, unchanged contents
// compress to the original bytes.
std::optional<Compressed> Deflate(Bytes contents) {
  z_stream stream{};
  if (deflateInit2(&stream, Z_BEST_SPEED, Z_DEFLATED, -MAX_WBITS, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK)
    return std::nullopt;
  Compressed result;
  const uLong bound = deflateBound(&stream, static_cast<uLong>(contents.size()));
  if (bound > std::numeric_limits<uInt>::max()) {
    deflateEnd(&stream);
    return std::nullopt;
  }
  result.data.resize(bound);
  stream.next_in = const_cast<Bytef*>(contents.data());
  stream.avail_in = static_cast<uInt>(contents.size());
  stream.next_out = result.data.data();
  stream.avail_out = static_cast<uInt>(result.data.size());
  const int status = deflate(&stream, Z_FINISH);
  result.is_text = stream.data_type == Z_TEXT;
  result.data.resize(stream.total_out);
  deflateEnd(&stream);
  if (status != Z_STREAM_END) return std::nullopt;
  return result;
}

}  // namespace

struct ContainerEditor::State {
  std::vector<uint8_t> data;
  Layout layout;

  [[nodiscard]] const Member* Find(std::string_view name) const {
    for (const Member& member : layout.members)
      if (!member.removed && member.name == name) return &member;
    return nullptr;
  }
  [[nodiscard]] Member* Find(std::string_view name) {
    return const_cast<Member*>(std::as_const(*this).Find(name));
  }
  // Returns the local record of a member, edited or not.
  [[nodiscard]] Bytes Record(const Member& member) const {
    if (!member.record.empty()) return member.record;
    return Bytes(data).subspan(member.begin, member.end - member.begin);
  }
};

ContainerEditor::ContainerEditor(std::unique_ptr<State> state)
    : state_(std::move(state)) {}
ContainerEditor::ContainerEditor(ContainerEditor&&) noexcept = default;
ContainerEditor& ContainerEditor::operator=(ContainerEditor&&) noexcept =
    default;
ContainerEditor::~ContainerEditor() = default;

Result<ContainerEditor> ContainerEditor::Open(
    const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file)
    return Result<ContainerEditor>::Err("Cannot open file: " + path.string());
  const auto size = file.tellg();
  if (size <= 0)
    return Result<ContainerEditor>::Err("File is empty: " + path.string());
  std::vector<uint8_t> data(static_cast<std::size_t>(size));
  file.seekg(0);
  file.read(reinterpret_cast<char*>(data.data()), size);
  if (!file)
    return Result<ContainerEditor>::Err("Read error: " + path.string());
  return Parse(std::move(data));
}

Result<ContainerEditor> ContainerEditor::Parse(std::vector<uint8_t> data) {
  if (internal::IsOle2(data))
    return Result<ContainerEditor>::Err(
        "Editing SolidWorks pre-2015 files (OLE2/CFB) is not supported");
  if (internal::IsZipOpc(data))
    return Result<ContainerEditor>::Err(
        "ZIP/OPC (3DExperience) format is not supported");
  if (!internal::IsModernSwx(data))
    return Result<ContainerEditor>::Err(
        "Unrecognised SolidWorks container format");

  // The end record is close to the end of the file, behind it only decoys
  // follow.
  for (std::size_t at = data.size() - std::min(data.size(), kEndRecordSize) + 1;
       at-- > kFileHeaderSize;) {
    if (auto layout = ReadLayout(data, at)) {
      auto state = std::make_unique<State>();
      state->data = std::move(data);
      state->layout = std::move(*layout);
      return Result<ContainerEditor>::Ok(ContainerEditor(std::move(state)));
    }
  }
  return Result<ContainerEditor>::Err(
      "The stream directory is missing or damaged");
}

std::vector<std::string> ContainerEditor::stream_names() const {
  std::vector<std::string> names;
  for (const Member& member : state_->layout.members)
    if (!member.removed) names.push_back(member.name);
  return names;
}

bool ContainerEditor::Contains(std::string_view name) const {
  return state_->Find(name) != nullptr;
}

Result<std::vector<uint8_t>> ContainerEditor::ReadStream(
    std::string_view name) const {
  using Contents = Result<std::vector<uint8_t>>;
  const Member* member = state_->Find(name);
  if (member == nullptr)
    return Contents::Err("No such stream: " + std::string(name));
  const Bytes record = state_->Record(*member);
  auto contents = internal::InflateRaw(
      record.subspan(kLocalHeaderSize + member->name.size()));
  if (!contents || contents->size() != ReadLe(record, 22, 4) ||
      crc32(0, contents->data(), static_cast<uInt>(contents->size())) !=
          ReadLe(record, 14, 4))
    return Contents::Err("Stream is damaged: " + std::string(name));
  return Contents::Ok(std::move(*contents));
}

Result<bool> ContainerEditor::SetStream(std::string_view name,
                                        std::span<const uint8_t> contents) {
  if (name.size() > kMaxNameSize ||
      !internal::IsValidStreamName(std::string(name)))
    return Result<bool>::Err("Invalid stream name");
  const auto compressed =
      contents.size() <= kMaxContentsSize ? Deflate(contents) : std::nullopt;
  if (!compressed || compressed->data.size() > kMaxCompressedSize)
    return Result<bool>::Err("Stream is too large: " + std::string(name));

  auto& members = state_->layout.members;
  Member* member = state_->Find(name);
  const bool exists = member != nullptr;
  if (!exists) {
    // Take signatures and time stamp from the last stream of the file.
    const Member& last = members.back();
    const Bytes last_record = state_->Record(last);
    Member added;
    added.name = name;
    added.record.assign(last_record.begin(),
                        last_record.begin() + kLocalHeaderSize);
    added.central.assign(last.central.begin(),
                         last.central.begin() + kCentralHeaderSize);
    std::vector<uint8_t> encoded;
    for (const char c : name)
      encoded.push_back(
          internal::RolByte(static_cast<uint8_t>(c), 8 - (state_->data[7] & 7)));
    Append(added.record, encoded);
    Append(added.central, encoded);
    WriteLe(added.record, 26, static_cast<uint32_t>(name.size()), 2);
    WriteLe(added.central, 28, static_cast<uint32_t>(name.size()), 2);
    WriteLe(added.central, 36, compressed->is_text ? 1 : 0, 2);
    WriteLe(added.central, 38, 0, 4);
    members.push_back(std::move(added));
    member = &members.back();
  }

  const Bytes old_record = state_->Record(*member);
  std::vector<uint8_t> record(
      old_record.begin(),
      old_record.begin() + kLocalHeaderSize + member->name.size());
  const uint32_t crc = static_cast<uint32_t>(
      crc32(0, contents.data(), static_cast<uInt>(contents.size())));
  // The same three fields follow the marker and the time stamp in both headers.
  const std::array<uint32_t, 3> fields = {
      crc, static_cast<uint32_t>(compressed->data.size()),
      static_cast<uint32_t>(contents.size())};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    WriteLe(record, 14 + 4 * i, fields[i], 4);
    WriteLe(member->central, 16 + 4 * i, fields[i], 4);
  }
  Append(record, compressed->data);
  member->record = std::move(record);
  return Result<bool>::Ok(exists);
}

bool ContainerEditor::RemoveStream(std::string_view name) {
  Member* member = state_->Find(name);
  if (member == nullptr) return false;
  member->removed = true;
  return true;
}

Result<std::vector<uint8_t>> ContainerEditor::Serialize() const {
  using Output = Result<std::vector<uint8_t>>;
  const Bytes data = state_->data;
  const Layout& layout = state_->layout;

  std::vector<uint8_t> out(data.begin(), data.begin() + kFileHeaderSize);
  std::vector<uint8_t> directory;
  std::size_t count = 0;
  std::size_t position = kFileHeaderSize;
  for (const Member& member : layout.members) {
    if (member.end != 0) {
      Append(out, data.subspan(position, member.begin - position));
      position = member.end;
    }
    if (member.removed) continue;
    const std::size_t offset = out.size() - kFileHeaderSize;
    if (offset > std::numeric_limits<uint32_t>::max())
      return Output::Err("The file exceeds 4 GiB");
    const std::size_t entry = directory.size();
    Append(directory, member.central);
    WriteLe(directory, entry + 42, static_cast<uint32_t>(offset), 4);
    Append(out, state_->Record(member));
    ++count;
  }
  if (count == 0) return Output::Err("A file needs at least one stream");
  if (count > std::numeric_limits<uint16_t>::max())
    return Output::Err("The file has more than 65535 streams");
  Append(out, data.subspan(position, layout.directory_begin - position));
  Append(directory, data.subspan(layout.entries_end,
                                 layout.end_record - layout.entries_end));

  const std::size_t offset = out.size() - kFileHeaderSize;
  if (offset > std::numeric_limits<uint32_t>::max() ||
      directory.size() > std::numeric_limits<uint32_t>::max())
    return Output::Err("The file exceeds 4 GiB");
  Append(out, directory);
  const std::size_t end_record = out.size();
  Append(out, data.subspan(layout.end_record));
  WriteLe(out, end_record + 8, static_cast<uint32_t>(count), 2);
  WriteLe(out, end_record + 10, static_cast<uint32_t>(count), 2);
  WriteLe(out, end_record + 12, static_cast<uint32_t>(directory.size()), 4);
  WriteLe(out, end_record + 16, static_cast<uint32_t>(offset), 4);
  return Output::Ok(std::move(out));
}

Result<uint64_t> ContainerEditor::Save(
    const std::filesystem::path& path) const {
  const auto data = Serialize();
  if (!data.ok()) return Result<uint64_t>::Err(data.error());
  if (auto error = internal::ReplaceFile(path, data.value()))
    return Result<uint64_t>::Err(std::move(*error));
  return Result<uint64_t>::Ok(data.value().size());
}

}  // namespace openswx
