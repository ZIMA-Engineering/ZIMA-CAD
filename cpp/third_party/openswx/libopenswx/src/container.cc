// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/container.h"

#include "openparasolid/parser.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <span>
#include <string_view>
#include <utility>

#include "internal/modern_parser.h"
#include "internal/ole2_parser.h"
#include "internal/decompressor.h"
#include "internal/stream_store.h"

namespace openswx {

namespace {

Result<std::vector<uint8_t>> ReadFile(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    return Result<std::vector<uint8_t>>::Err("Cannot open file: " +
                                              path.string());
  }

  const auto size = file.tellg();
  if (size <= 0) {
    return Result<std::vector<uint8_t>>::Err("File is empty: " + path.string());
  }

  std::vector<uint8_t> data(static_cast<std::size_t>(size));
  file.seekg(0);
  file.read(reinterpret_cast<char*>(data.data()), size);
  if (!file) {
    return Result<std::vector<uint8_t>>::Err("Read error: " + path.string());
  }
  return Result<std::vector<uint8_t>>::Ok(std::move(data));
}

uint32_t ReadU32Le(std::span<const uint8_t> bytes, std::size_t offset) {
  return static_cast<uint32_t>(bytes[offset]) |
         (static_cast<uint32_t>(bytes[offset + 1]) << 8) |
         (static_cast<uint32_t>(bytes[offset + 2]) << 16) |
         (static_cast<uint32_t>(bytes[offset + 3]) << 24);
}

}  // namespace

Result<ContainerInspection> InspectContainer(
    const std::filesystem::path& path) {
  auto read_result = ReadFile(path);
  if (!read_result.ok()) {
    return Result<ContainerInspection>::Err(read_result.error());
  }
  return InspectContainer(std::span<const uint8_t>(read_result.value()));
}

Result<ContainerInspection> InspectContainer(std::span<const uint8_t> bytes) {
  if (bytes.empty()) {
    return Result<ContainerInspection>::Err("Container data is empty");
  }
  if (internal::IsZipOpc(bytes)) {
    return Result<ContainerInspection>::Err(
        "ZIP/OPC (3DExperience) format is not supported");
  }
  const bool legacy = internal::IsOle2(bytes);
  if (!legacy && !internal::IsModernSwx(bytes)) {
    return Result<ContainerInspection>::Err(
        "Unrecognised SolidWorks container format");
  }

  ContainerInspection inspection;
  internal::StreamMap streams;
  if (legacy) {
    inspection.kind = ContainerKind::kLegacy;
    inspection.file_size = bytes.size();
    if (!internal::ParseOle2Format(bytes, streams, &inspection)) {
      return Result<ContainerInspection>::Err(
          "Failed to parse SolidWorks pre-2015 container (OLE2/CFB)");
    }
  } else if (!internal::ParseModernFormat(bytes, streams, &inspection)) {
    return Result<ContainerInspection>::Err(
        "Failed to parse modern SolidWorks container");
  }
  for (auto& info : inspection.streams) {
    if (!info.selected_as_primary) continue;
    const auto stream = streams.find(info.name);
    if (stream != streams.end()) info.decoded_data = std::move(stream->second);
  }
  return Result<ContainerInspection>::Ok(std::move(inspection));
}

namespace {

bool HasParasolidSignature(std::span<const uint8_t> data) {
  return data.size() >= 4u && data[0] == 'P' && data[1] == 'S' &&
         data[2] == 0u && data[3] == 0u;
}

std::vector<EmbeddedParasolidStream>
ScanParasolidBlocks(std::span<const uint8_t> decoded_stream,
                    std::vector<ParasolidExtractionIssue> *issues,
                    std::string_view source_stream, uint64_t *wrapper_count,
                    uint64_t *non_parasolid_block_count = nullptr) {
  // The marker is also used by cad readers that identify SolidWorks' embedded
  // Parasolid wrapper.  Records around it are ordinary SolidWorks serialized
  // objects and have variable size, therefore marker scanning is intentional.
  static constexpr std::array<uint8_t, 16> kMarker = {
      0x23, 0x1D, 0xD5, 0x71, 0xDA, 0x81, 0x48, 0xA2,
      0xA8, 0x58, 0x98, 0xB2, 0x1B, 0x89, 0xEF, 0x99};
  static constexpr std::size_t kHeaderSize = kMarker.size() + 8;

  std::vector<EmbeddedParasolidStream> result;
  auto cursor = decoded_stream.begin();
  while (cursor != decoded_stream.end()) {
    const auto marker =
        std::search(cursor, decoded_stream.end(), kMarker.begin(), kMarker.end());
    if (marker == decoded_stream.end()) break;

    const std::size_t offset =
        static_cast<std::size_t>(marker - decoded_stream.begin());
    if (wrapper_count)
      ++*wrapper_count;
    const auto issue = [&](std::string message) {
      if (issues)
        issues->push_back(
            {std::string(source_stream), offset, std::move(message)});
    };
    if (decoded_stream.size() - offset < kHeaderSize) {
      issue("truncated_wrapper_header");
      break;
    }
    constexpr std::size_t kMaximumStreamSize = 128u * 1024u * 1024u;
    const std::size_t frame_start = offset + kMarker.size();
    std::size_t section_end = decoded_stream.size();
    bool chained = false;
    if (offset >= 4u) {
      const std::size_t chain_length = ReadU32Le(decoded_stream, offset - 4u);
      if (chain_length >= kHeaderSize &&
          (chain_length <= decoded_stream.size() - offset || offset == 4u)) {
        if (chain_length > decoded_stream.size() - offset) {
          issue("truncated_chain_section");
          cursor = marker + 1;
          continue;
        }
        chained = true;
        section_end = offset + chain_length;
      }
    }
    EmbeddedParasolidStream stream;
    stream.marker_offset = offset;
    if (chained)
      stream.section_offset = offset - 4u;
    std::size_t frame_at = frame_start;
    bool valid = true;
    while (frame_at < section_end) {
      const auto remaining =
          decoded_stream.subspan(frame_at, section_end - frame_at);
      if (chained && std::all_of(remaining.begin(), remaining.end(),
                                 [](uint8_t byte) { return byte == 0u; })) {
        frame_at = section_end;
        break;
      }
      if (remaining.size() < 8u) {
        issue("truncated_frame_header");
        valid = false;
        break;
      }
      const uint32_t uncompressed_size = ReadU32Le(decoded_stream, frame_at);
      const uint32_t compressed_size = ReadU32Le(decoded_stream, frame_at + 4u);
      const std::size_t payload_offset = frame_at + 8u;
      if (compressed_size == 0u || uncompressed_size == 0u) {
        issue("empty_frame");
        valid = false;
        break;
      }
      if (compressed_size > section_end - payload_offset) {
        issue("truncated_wrapper_payload");
        valid = false;
        break;
      }
      if (uncompressed_size > kMaximumStreamSize - stream.data.size()) {
        issue("stream_size_limit");
        valid = false;
        break;
      }
      const auto compressed =
          decoded_stream.subspan(payload_offset, compressed_size);
      std::size_t consumed_size = 0;
      auto inflated =
          internal::InflateZlib(compressed, uncompressed_size, &consumed_size);
      if (!inflated) {
        issue("decompression_failed_or_size_limit");
        valid = false;
        break;
      }
      if (consumed_size != compressed_size) {
        issue("compressed_size_mismatch");
        valid = false;
        break;
      }
      if (inflated->size() != uncompressed_size) {
        issue("uncompressed_size_mismatch");
        valid = false;
        break;
      }
      stream.frames.push_back({frame_at, uncompressed_size, compressed_size});
      stream.uncompressed_size += uncompressed_size;
      stream.compressed_size += compressed_size;
      stream.data.insert(stream.data.end(), inflated->begin(), inflated->end());
      frame_at = payload_offset + compressed_size;
      if (!chained)
        break;
    }
    if (valid && stream.frames.empty())
      issue("empty_chain_section");
    if (valid && !stream.frames.empty()) {
      stream.stored_size = frame_at - stream.section_offset.value_or(offset);
      if (HasParasolidSignature(stream.data)) {
        result.push_back(std::move(stream));
      } else if (non_parasolid_block_count) {
        // The wrapper also carries unrelated serialized SolidWorks objects.
        ++*non_parasolid_block_count;
      }
      cursor = decoded_stream.begin() + static_cast<std::ptrdiff_t>(frame_at);
      continue;
    }

    // A false-positive or damaged candidate must not hide a later valid block.
    cursor = marker + 1;
  }
  return result;
}

// Reads the geometry streams of SolidWorks 2005 and earlier: blocks of a
// uint32 LE size and PKWARE compressed data that fill the whole stream. In
// version 2200 a zero byte precedes them.
std::vector<EmbeddedParasolidStream> ReadImplodedBlocks(
    std::span<const uint8_t> data, std::string_view source_stream,
    std::vector<ParasolidExtractionIssue>& issues) {
  std::vector<EmbeddedParasolidStream> result;
  const auto fits = [&](std::size_t at) {
    if (data.size() - at < 4u) return false;
    const uint32_t size = ReadU32Le(data, at);
    return size != 0u && size <= data.size() - at - 4u;
  };
  std::size_t at = data[0] == 0u && !fits(0) ? 1 : 0;
  while (at < data.size()) {
    if (!fits(at)) {
      issues.push_back(
          {std::string(source_stream), at, "invalid_imploded_block_size"});
      break;
    }
    const uint32_t size = ReadU32Le(data, at);
    auto exploded = internal::Explode(data.subspan(at + 4u, size));
    if (!exploded || !HasParasolidSignature(*exploded)) {
      issues.push_back(
          {std::string(source_stream), at, "invalid_imploded_block"});
      break;
    }
    EmbeddedParasolidStream block;
    block.marker_offset = at;
    block.uncompressed_size = exploded->size();
    block.compressed_size = size;
    block.frames.push_back(
        {at, static_cast<uint32_t>(exploded->size()), size});
    block.stored_size = 4u + uint64_t{size};
    block.data = std::move(*exploded);
    result.push_back(std::move(block));
    at += 4u + std::size_t{size};
  }
  return result;
}

// Returns whether a stream holds the bodies of a configuration.
bool IsBodyStream(std::string_view name) {
  return name.starts_with("Contents/Config-") &&
         (name.ends_with("-Partition") || name.ends_with("-Body"));
}

bool ReadParasolidHeader(ParasolidPayload &result) {
  const auto parsed =
      openparasolid::ParasolidReader::ReadCommonHeader(result.payload.data);
  if (!parsed.ok())
    return false;
  const auto &header = parsed.value();
  result.description = header.description;
  result.schema = header.schema;
  switch (header.kind) {
  case openparasolid::StreamKind::kTransmit:
    result.kind = ParasolidPayloadKind::kTransmit;
    break;
  case openparasolid::StreamKind::kPartition:
    result.kind = ParasolidPayloadKind::kPartition;
    break;
  case openparasolid::StreamKind::kDeltas:
    result.kind = ParasolidPayloadKind::kDeltas;
    break;
  case openparasolid::StreamKind::kUnknown:
    result.kind = ParasolidPayloadKind::kUnknown;
    break;
  }
  return true;
}

std::optional<uint32_t> ConfigurationIndex(std::string_view name) {
  if (name.starts_with("Contents/")) name.remove_prefix(9);
  constexpr std::string_view prefix = "Config-";
  if (!name.starts_with(prefix))
    return std::nullopt;
  name.remove_prefix(prefix.size());
  const auto separator = name.find('-');
  if (separator == std::string_view::npos || separator == 0u)
    return std::nullopt;
  uint32_t index = 0;
  const auto end = name.data() + separator;
  const auto parsed = std::from_chars(name.data(), end, index);
  if (parsed.ec != std::errc{} || parsed.ptr != end)
    return std::nullopt;
  return index;
}

} // namespace

std::vector<EmbeddedParasolidStream>
ExtractEmbeddedParasolidStreams(std::span<const uint8_t> decoded_stream) {
  return ScanParasolidBlocks(decoded_stream, nullptr, {}, nullptr);
}

ParasolidExtraction
ExtractParasolidStreams(const ContainerInspection &inspection) {
  ParasolidExtraction result;
  for (const auto &stream : inspection.streams) {
    if (stream.status != StreamDecodeStatus::kDecoded &&
        stream.status != StreamDecodeStatus::kEmpty) {
      result.issues.push_back(
          {stream.name, std::nullopt,
           std::string("container_stream_") + ToString(stream.status)});
      continue;
    }
    if (!stream.selected_as_primary)
      continue;
    // Virtual components of legacy files are complete compound files whose
    // streams are split into sectors.
    if (inspection.kind == ContainerKind::kLegacy &&
        internal::IsOle2(stream.decoded_data))
      continue;
    ++result.inspected_stream_count;
    const uint64_t previous_wrappers = result.wrapper_count;
    auto blocks = ScanParasolidBlocks(stream.decoded_data, &result.issues,
                                      stream.name, &result.wrapper_count,
                                      &result.non_parasolid_block_count);
    if (inspection.kind == ContainerKind::kLegacy &&
        result.wrapper_count == previous_wrappers &&
        !stream.decoded_data.empty() && IsBodyStream(stream.name)) {
      blocks = ReadImplodedBlocks(stream.decoded_data, stream.name,
                                  result.issues);
      result.wrapper_count += blocks.size();
    }
    for (auto &block : blocks) {
      ParasolidPayload payload;
      payload.source_stream = stream.name;
      payload.container_marker_offset = stream.marker_offset;
      payload.configuration_index = ConfigurationIndex(stream.name);
      payload.ghost_partition = stream.name.ends_with("-GhostPartition");
      payload.payload = std::move(block);
      payload.header_valid = ReadParasolidHeader(payload);
      if (!payload.header_valid)
        result.issues.push_back({stream.name, payload.payload.marker_offset,
                                 "unrecognised_parasolid_header"});
      result.payloads.push_back(std::move(payload));
    }
  }
  return result;
}

const char *ToString(ParasolidPayloadKind kind) noexcept {
  switch (kind) {
  case ParasolidPayloadKind::kTransmit:
    return "transmit";
  case ParasolidPayloadKind::kPartition:
    return "partition";
  case ParasolidPayloadKind::kDeltas:
    return "deltas";
  case ParasolidPayloadKind::kUnknown:
    return "unknown";
  }
  return "unknown";
}

const char* ToString(StreamDecodeStatus status) noexcept {
  switch (status) {
    case StreamDecodeStatus::kDecoded: return "decoded";
    case StreamDecodeStatus::kEmpty: return "empty";
    case StreamDecodeStatus::kTruncatedHeader: return "truncated_header";
    case StreamDecodeStatus::kNameTooLarge: return "name_too_large";
    case StreamDecodeStatus::kCompressedSizeTooLarge:
      return "compressed_size_too_large";
    case StreamDecodeStatus::kTruncatedName: return "truncated_name";
    case StreamDecodeStatus::kInvalidName: return "invalid_name";
    case StreamDecodeStatus::kTruncatedPayload: return "truncated_payload";
    case StreamDecodeStatus::kDecompressionFailed:
      return "decompression_failed";
    case StreamDecodeStatus::kUncompressedSizeMismatch:
      return "uncompressed_size_mismatch";
    case StreamDecodeStatus::kCrcMismatch: return "crc_mismatch";
  }
  return "unknown";
}

}  // namespace openswx
