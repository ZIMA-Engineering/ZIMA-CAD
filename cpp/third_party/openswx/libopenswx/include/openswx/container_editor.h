// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

/// @file container_editor.h
/// @brief Replaces, adds and removes streams in modern SolidWorks files.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "openswx/document.h"

namespace openswx {

/// @brief Edits the streams of a modern (2015+) SolidWorks file in memory.
///
/// Only the edited streams and the directory change. All other bytes,
/// including records whose meaning is unknown, are kept in place, so a file
/// without edits serializes to identical bytes.
///
/// The editor does not interpret stream contents. Keeping related streams
/// consistent with each other is up to the caller.
class ContainerEditor {
 public:
  /// @brief Reads the file at @p path. The file itself is not modified.
  [[nodiscard]] static Result<ContainerEditor> Open(
      const std::filesystem::path& path);

  /// @brief Reads a file that is already in memory.
  ///
  /// Fails for legacy OLE2 and ZIP/OPC files, and if the stream directory is
  /// missing or contradicts the streams.
  [[nodiscard]] static Result<ContainerEditor> Parse(
      std::vector<uint8_t> data);

  ContainerEditor(ContainerEditor&&) noexcept;
  ContainerEditor& operator=(ContainerEditor&&) noexcept;
  ~ContainerEditor();

  /// @brief Returns the names of all streams in file order.
  [[nodiscard]] std::vector<std::string> stream_names() const;

  /// @brief Returns true if a stream with this exact name exists.
  [[nodiscard]] bool Contains(std::string_view name) const;

  /// @brief Returns the uncompressed contents of a stream.
  ///
  /// Fails if the stream does not exist or is damaged.
  [[nodiscard]] Result<std::vector<uint8_t>> ReadStream(
      std::string_view name) const;

  /// @brief Replaces the contents of a stream, or adds it as the last one.
  ///
  /// Names consist of 1 to 499 printable ASCII characters.
  /// @return true if an existing stream was replaced, false if it was added.
  [[nodiscard]] Result<bool> SetStream(std::string_view name,
                                       std::span<const uint8_t> contents);

  /// @brief Removes a stream. Returns false if it does not exist.
  bool RemoveStream(std::string_view name);

  /// @brief Returns the complete file with all edits.
  [[nodiscard]] Result<std::vector<uint8_t>> Serialize() const;

  /// @brief Writes the file with all edits to @p path.
  ///
  /// The data is written to a temporary file in the same directory, which then
  /// replaces @p path. An existing file stays untouched if writing fails.
  /// @return The number of bytes written.
  [[nodiscard]] Result<uint64_t> Save(const std::filesystem::path& path) const;

 private:
  struct State;
  explicit ContainerEditor(std::unique_ptr<State> state);

  std::unique_ptr<State> state_;
};

}  // namespace openswx
