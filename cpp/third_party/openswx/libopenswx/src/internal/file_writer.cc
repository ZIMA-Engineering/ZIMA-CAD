// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "internal/file_writer.h"

#include <cerrno>
#include <cstdio>
#include <random>
#include <system_error>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace openswx::internal {

namespace {

namespace fs = std::filesystem;

// Creates a new file and fails if the path exists.
std::FILE* CreateExclusive(const fs::path& path) {
#ifdef _WIN32
  return _wfopen(path.c_str(), L"wbx");
#else
  return std::fopen(path.c_str(), "wbx");
#endif
}

bool WriteAndClose(std::FILE* file, std::span<const uint8_t> data) {
  bool ok = std::fwrite(data.data(), 1, data.size(), file) == data.size();
  ok = std::fflush(file) == 0 && ok;
#ifndef _WIN32
  ok = ok && fsync(fileno(file)) == 0;
#endif
  return std::fclose(file) == 0 && ok;
}

}  // namespace

std::optional<std::string> ReplaceFile(const fs::path& path,
                                       std::span<const uint8_t> data) {
  std::error_code error;
  fs::path target = path;
  if (fs::is_symlink(fs::symlink_status(path, error))) {
    target = fs::canonical(path, error);
    if (error) return "Cannot resolve link: " + path.string();
  }
  const fs::file_status status = fs::status(target, error);
  if (fs::exists(status) && !fs::is_regular_file(status))
    return "Not a regular file: " + path.string();

  error.clear();  // a missing target is reported as an error, too

  std::random_device random;
  fs::path temporary;
  std::FILE* file = nullptr;
  for (int attempt = 0; attempt < 16 && file == nullptr; ++attempt) {
    temporary = target;
    temporary += "." + std::to_string(random()) + ".tmp";
    file = CreateExclusive(temporary);
    if (file == nullptr && errno != EEXIST) break;
  }
  if (file == nullptr)
    return "Cannot create a temporary file for: " + path.string();

  std::optional<std::string> failure;
  if (!WriteAndClose(file, data)) {
    failure = "Write error: " + path.string();
  } else {
    if (fs::exists(status)) fs::permissions(temporary, status.permissions(), error);
    if (!error) fs::rename(temporary, target, error);
    if (error)
      failure = "Cannot replace " + path.string() + ": " + error.message();
  }
  if (failure) {
    std::error_code ignored;
    fs::remove(temporary, ignored);
  }
  return failure;
}

}  // namespace openswx::internal
