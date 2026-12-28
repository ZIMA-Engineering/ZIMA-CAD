// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/record_reader.h — Sequential reader for little-endian data.

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

namespace openswx::internal {

/// Reads one value after the other and remembers whether the data was too
/// short. Missing values are zero.
class RecordReader {
 public:
  explicit RecordReader(std::span<const uint8_t> data) : data_(data) {}

  [[nodiscard]] bool ok() const { return ok_; }
  [[nodiscard]] std::span<const uint8_t> rest() const { return data_; }

  std::span<const uint8_t> Take(std::size_t count) {
    if (count > data_.size()) {
      ok_ = false;
      data_ = {};
      return {};
    }
    const std::span<const uint8_t> taken = data_.first(count);
    data_ = data_.subspan(count);
    return taken;
  }

  uint8_t U8() { return static_cast<uint8_t>(Unsigned(1)); }
  uint16_t U16() { return static_cast<uint16_t>(Unsigned(2)); }
  int I16() { return static_cast<int16_t>(U16()); }
  uint32_t U32() { return static_cast<uint32_t>(Unsigned(4)); }
  double F64() { return std::bit_cast<double>(Unsigned(8)); }

 private:
  uint64_t Unsigned(std::size_t count) {
    uint64_t value = 0;
    const std::span<const uint8_t> bytes = Take(count);
    for (std::size_t index = bytes.size(); index-- > 0;)
      value = value << 8 | bytes[index];
    return value;
  }

  std::span<const uint8_t> data_;
  bool ok_ = true;
};

}  // namespace openswx::internal
