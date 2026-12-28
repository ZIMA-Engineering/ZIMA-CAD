// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/decompressor.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <utility>

#include "internal/byte_reader.h"

namespace openswx::internal {

namespace {

constexpr std::size_t kMaxInflatedSize = 128u * 1024u * 1024u;  // 128 MiB

std::optional<std::vector<uint8_t>>
InflateRawImpl(const uint8_t *data, std::size_t size,
               std::size_t hint_uncompressed, int window_bits,
               std::size_t *consumed_size = nullptr) {
  if (consumed_size)
    *consumed_size = 0;
  if (size == 0) return std::vector<uint8_t>{};
  if (hint_uncompressed > kMaxInflatedSize) return std::nullopt;
  if (size > std::numeric_limits<uInt>::max()) return std::nullopt;

  // Start with the hinted size, grow as needed.
  std::size_t out_cap =
      hint_uncompressed > 0 ? hint_uncompressed : size * 4;
  if (out_cap == 0) out_cap = size;
  if (out_cap > kMaxInflatedSize) out_cap = kMaxInflatedSize;

  std::vector<uint8_t> out(out_cap);

  z_stream strm{};
  strm.next_in = const_cast<Bytef*>(data);
  strm.avail_in = static_cast<uInt>(size);

  if (inflateInit2(&strm, window_bits) != Z_OK) return std::nullopt;

  int ret = Z_OK;
  while (ret == Z_OK) {
    strm.next_out = out.data() + strm.total_out;
    strm.avail_out = static_cast<uInt>(out.size() - strm.total_out);

    ret = inflate(&strm, Z_NO_FLUSH);
    if (ret == Z_STREAM_END) break;
    if (ret != Z_OK) {
      inflateEnd(&strm);
      return std::nullopt;
    }
    if (strm.avail_out == 0) {
      if (out.size() >= kMaxInflatedSize) {
        inflateEnd(&strm);
        return std::nullopt;
      }
      // Output buffer too small — double it.
      const std::size_t new_size =
          std::min(kMaxInflatedSize, out.size() * 2);
      out.resize(new_size);
    }
  }

  std::size_t actual_size = strm.total_out;
  if (consumed_size)
    *consumed_size = strm.total_in;
  inflateEnd(&strm);
  out.resize(actual_size);
  return out;
}

// Canonical Huffman code of the PKWARE format.
class ExplodeCode {
 public:
  // `runs` lists the code lengths of consecutive symbols: the low four bits
  // are the length, the high four bits the number of repetitions.
  template <std::size_t N>
  explicit ExplodeCode(const std::array<uint8_t, N>& runs) {
    std::vector<uint8_t> lengths;
    for (const uint8_t run : runs)
      lengths.insert(lengths.end(), (run >> 4) + 1u, run & 15);
    for (std::size_t length = 1; length <= kMaxLength; ++length) {
      for (std::size_t i = 0; i < lengths.size(); ++i) {
        if (lengths[i] != length) continue;
        symbols_.push_back(static_cast<uint8_t>(i));
        ++counts_[length];
      }
    }
  }

  // Reads a symbol with `next_bit`. The bits of codes are stored inverted.
  template <typename NextBit>
  std::optional<unsigned> Read(NextBit next_bit) const {
    unsigned code = 0;
    unsigned first = 0;  // first code of the current length
    std::size_t index = 0;
    for (std::size_t length = 1; length <= kMaxLength; ++length) {
      code = code << 1 | (next_bit() ^ 1u);
      first <<= 1;
      if (code < first + counts_[length]) return symbols_[index + code - first];
      index += counts_[length];
      first += counts_[length];
    }
    return std::nullopt;
  }

 private:
  static constexpr std::size_t kMaxLength = 13;
  std::array<unsigned, kMaxLength + 1> counts_{};
  std::vector<uint8_t> symbols_;
};

}  // namespace

std::optional<std::vector<uint8_t>> InflateRaw(
    std::span<const uint8_t> compressed) {
  // wbits = -15 selects raw deflate (no zlib header).
  return InflateRawImpl(compressed.data(), compressed.size(), 0, -15);
}

std::optional<std::vector<uint8_t>>
InflateZlib(std::span<const uint8_t> compressed, std::size_t hint_uncompressed,
            std::size_t *consumed_size) {
  // wbits = 15 expects the standard two-byte zlib header and checksum trailer.
  return InflateRawImpl(compressed.data(), compressed.size(), hint_uncompressed,
                        15, consumed_size);
}

std::optional<std::vector<uint8_t>> InflateZlb(
    std::span<const uint8_t> zlb_block) {
  constexpr std::size_t kMarkerSize = 16;
  constexpr std::size_t kFrameHeaderSize = 8;
  if (zlb_block.size() < kMarkerSize + kFrameHeaderSize) return std::nullopt;

  std::vector<uint8_t> result;
  auto rest = zlb_block.subspan(kMarkerSize);
  while (!rest.empty()) {
    if (rest.size() < kFrameHeaderSize) return std::nullopt;
    const std::size_t usz = ReadU32LeAt(rest, 0);
    const std::size_t csz = ReadU32LeAt(rest, 4);
    rest = rest.subspan(kFrameHeaderSize);
    if (usz == 0 && csz == 0) break;  // terminator
    if (usz == 0 || csz == 0 || csz > rest.size()) return std::nullopt;
    if (usz > kMaxInflatedSize - result.size()) return std::nullopt;

    const auto payload = rest.first(csz);
    auto frame = InflateRawImpl(payload.data(), csz, usz, 15);
    if (!frame) frame = InflateRawImpl(payload.data(), csz, usz, -15);
    if (!frame || frame->size() != usz) return std::nullopt;

    if (result.empty()) {
      result = std::move(*frame);
    } else {
      result.insert(result.end(), frame->begin(), frame->end());
    }
    rest = rest.subspan(csz);
  }
  return result;
}

std::optional<std::vector<uint8_t>> Explode(
    std::span<const uint8_t> compressed) {
  static const ExplodeCode literal_code(std::to_array<uint8_t>(
      {11,  124, 8,   7,   28,  7,   188, 13,  76,  4,   10,  8,   12,  10,
       12,  10,  8,   23,  8,   9,   7,   6,   7,   8,   7,   6,   55,  8,
       23,  24,  12,  11,  7,   9,   11,  12,  6,   7,   22,  5,   7,   24,
       6,   11,  9,   6,   7,   22,  7,   11,  38,  7,   9,   8,   25,  11,
       8,   11,  9,   12,  8,   12,  5,   38,  5,   38,  5,   11,  7,   5,
       6,   21,  6,   10,  53,  8,   7,   24,  10,  27,  44,  253, 253, 253,
       252, 252, 252, 13,  12,  45,  12,  45,  12,  61,  12,  45,  44,  173}));
  static const ExplodeCode length_code(
      std::to_array<uint8_t>({2, 35, 36, 53, 38, 23}));
  static const ExplodeCode distance_code(
      std::to_array<uint8_t>({2, 20, 53, 230, 247, 151, 248}));
  // Copy length for each symbol of length_code, plus the value of extra bits.
  constexpr std::array<uint16_t, 16> kLengthBase = {
      3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264};
  constexpr std::array<uint8_t, 16> kLengthBits = {0, 0, 0, 0, 0, 0, 0, 0,
                                                   1, 2, 3, 4, 5, 6, 7, 8};
  constexpr std::size_t kEndLength = 519;

  if (compressed.size() < 2) return std::nullopt;
  const bool coded_literals = compressed[0] == 1;
  const unsigned distance_bits = compressed[1];
  if (compressed[0] > 1 || distance_bits < 4 || distance_bits > 6)
    return std::nullopt;

  const std::size_t bit_count = compressed.size() * 8;
  std::size_t position = 16;
  // Returns 0 behind the end, which is checked after each step.
  const auto next_bit = [&]() -> unsigned {
    const std::size_t bit = position++;
    return bit < bit_count ? compressed[bit / 8] >> (bit % 8) & 1u : 0u;
  };
  const auto next_bits = [&](unsigned count) {
    unsigned value = 0;
    for (unsigned i = 0; i < count; ++i) value |= next_bit() << i;
    return value;
  };

  std::vector<uint8_t> out;
  while (position < bit_count) {
    if (next_bit() == 0) {
      const auto literal =
          coded_literals ? literal_code.Read(next_bit) : next_bits(8);
      if (!literal || position > bit_count || out.size() >= kMaxInflatedSize)
        return std::nullopt;
      out.push_back(static_cast<uint8_t>(*literal));
      continue;
    }
    const auto symbol = length_code.Read(next_bit);
    if (!symbol) return std::nullopt;
    const std::size_t length =
        kLengthBase[*symbol] + next_bits(kLengthBits[*symbol]);
    if (length == kEndLength) {
      if (position > bit_count) return std::nullopt;
      return out;
    }
    const auto high = distance_code.Read(next_bit);
    if (!high) return std::nullopt;
    const unsigned low_bits = length == 2 ? 2 : distance_bits;
    const std::size_t distance =
        (std::size_t{*high} << low_bits) + next_bits(low_bits) + 1;
    if (position > bit_count || distance > out.size() ||
        length > kMaxInflatedSize - out.size())
      return std::nullopt;
    for (std::size_t i = 0; i < length; ++i)
      out.push_back(out[out.size() - distance]);
  }
  return std::nullopt;
}

}  // namespace openswx::internal
