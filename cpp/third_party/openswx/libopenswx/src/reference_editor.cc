// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/reference_editor.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "internal/byte_reader.h"
#include "internal/utf16.h"
#include "internal/xml_text.h"

namespace openswx {

// SolidWorks finds referenced documents through the paths in Header2, a
// serialized MFC archive. Strings are stored as FF FE FF, length, UTF-16LE
// text. The archive refers to objects by index and not by position, so a path
// can be replaced in place even if its length changes. The file name without
// extension that follows it is an object that other records may share; it is
// not changed.
//
// SwDocMgrTempStorage/ReplaceRef tells SolidWorks to update the paths in the
// model data: a 32-bit count, followed by pairs of old and new path in the same
// string format.

namespace {

using internal::FoldCase;
using internal::ToUtf16;

constexpr const char* kHeader = "Header2";
constexpr const char* kReplacements = "SwDocMgrTempStorage/ReplaceRef";
constexpr const char* kComponentTree = "swXmlContents/COMPINSTANCETREE";
constexpr const char* kKeywords = "swXmlContents/KeyWords";
// Longer strings have a different length field, which was never observed.
constexpr std::size_t kMaxPathUnits = 254;

struct StoredString {
  std::size_t begin{};
  std::size_t end{};
  std::span<const uint8_t> units;
};

// Finds the string at offset, or returns std::nullopt if there is none.
std::optional<StoredString> ReadString(std::span<const uint8_t> data,
                                       std::size_t offset) {
  if (data.size() < 4 || offset > data.size() - 4 || data[offset] != 0xFF ||
      data[offset + 1] != 0xFE || data[offset + 2] != 0xFF)
    return std::nullopt;
  std::size_t units = data[offset + 3];
  std::size_t text = offset + 4;
  if (units == 0xFF) {
    if (data.size() - text < 2) return std::nullopt;
    units = data[text] | static_cast<std::size_t>(data[text + 1]) << 8;
    text += 2;
  }
  if ((data.size() - text) / 2 < units) return std::nullopt;
  return StoredString{offset, text + 2 * units, data.subspan(text, 2 * units)};
}

// Converts UTF-16LE to UTF-8. Unpaired surrogates give invalid UTF-8.
std::string ToUtf8(std::span<const uint8_t> units) {
  std::u16string text;
  for (std::size_t i = 0; i + 1 < units.size(); i += 2)
    text += static_cast<char16_t>(units[i] | units[i + 1] << 8);
  return internal::ToUtf8(text);
}

// Appends a string of at most kMaxPathUnits code units.
void AppendString(std::vector<uint8_t>& out, std::string_view text) {
  const std::u16string units = ToUtf16(text);
  out.insert(out.end(), {0xFF, 0xFE, 0xFF, static_cast<uint8_t>(units.size())});
  for (const char16_t unit : units) {
    out.push_back(static_cast<uint8_t>(unit & 0xFF));
    out.push_back(static_cast<uint8_t>(unit >> 8));
  }
}

std::string_view FileName(std::string_view path) {
  return path.substr(path.find_last_of("\\/") + 1);
}

std::string_view Extension(std::string_view path) {
  const std::string_view name = FileName(path);
  const std::size_t dot = name.rfind('.');
  return dot == std::string_view::npos ? std::string_view() : name.substr(dot);
}

bool IsModelPath(std::string_view path) {
  const std::string extension = FoldCase(Extension(path));
  const bool absolute = path.starts_with("\\\\") ||
                        (path.size() > 3 && path[1] == ':' && path[2] == '\\' &&
                         ((path[0] >= 'A' && path[0] <= 'Z') ||
                          (path[0] >= 'a' && path[0] <= 'z')));
  return absolute && FileName(path).size() > extension.size() &&
         (extension == ".sldprt" || extension == ".sldasm");
}

bool IsValidNewPath(std::string_view path) {
  if (!internal::IsXmlText(path) || !IsModelPath(path) ||
      ToUtf16(path).size() > kMaxPathUnits)
    return false;
  // The colon after the drive letter is the only one allowed.
  return path.find_first_of("/\"<>|?*\t\r\n") == std::string_view::npos &&
         path.find(':', path[1] == ':' ? 2 : 0) == std::string_view::npos;
}

struct StoredPath {
  std::size_t begin{};
  std::size_t end{};
  std::string text;
};

std::vector<StoredPath> FindModelPaths(std::span<const uint8_t> data) {
  std::vector<StoredPath> paths;
  for (std::size_t i = 0; i < data.size(); ++i) {
    const auto string = ReadString(data, i);
    if (!string || string->units.size() < 2) continue;
    // Skip most other strings without converting them.
    const uint8_t last = string->units[string->units.size() - 2] | 0x20;
    if (last != 't' && last != 'm') continue;
    std::string text = ToUtf8(string->units);
    if (!internal::IsXmlText(text) || !IsModelPath(text)) continue;
    paths.push_back({string->begin, string->end, std::move(text)});
    i = string->end - 1;
  }
  return paths;
}

// Records the replacement. An earlier replacement by old_path now leads to
// new_path directly, because the model data still has the earlier path.
std::optional<std::vector<uint8_t>> AddReplacement(
    std::span<const uint8_t> data, std::string_view old_path,
    std::string_view new_path) {
  const std::string folded = FoldCase(old_path);
  uint32_t count = 0;
  std::vector<uint8_t> pairs;
  bool found = false;
  if (!data.empty()) {
    const auto stored_count = internal::ByteReader(data).ReadU32Le();
    if (!stored_count) return std::nullopt;
    count = *stored_count;
    std::size_t position = 4;
    for (uint32_t i = 0; i < count; ++i) {
      const auto from = ReadString(data, position);
      if (!from) return std::nullopt;
      const auto to = ReadString(data, from->end);
      if (!to) return std::nullopt;
      position = to->end;
      const auto pair = data.subspan(from->begin, to->end - from->begin);
      if (FoldCase(ToUtf8(to->units)) == folded) {
        pairs.insert(pairs.end(), pair.begin(),
                     pair.begin() +
                         static_cast<std::ptrdiff_t>(to->begin - from->begin));
        AppendString(pairs, new_path);
        found = true;
      } else {
        pairs.insert(pairs.end(), pair.begin(), pair.end());
      }
    }
    if (position != data.size()) return std::nullopt;
  }
  if (!found) {
    if (ToUtf16(old_path).size() > kMaxPathUnits || count == UINT32_MAX)
      return std::nullopt;
    AppendString(pairs, old_path);
    AppendString(pairs, new_path);
    ++count;
  }
  std::vector<uint8_t> out;
  for (int shift = 0; shift < 32; shift += 8)
    out.push_back(static_cast<uint8_t>(count >> shift));
  out.insert(out.end(), pairs.begin(), pairs.end());
  return out;
}

// Replaces paths in one of the XML streams. They start with `prefix` in
// elements with `tag` and end with `terminator`. The folders can differ from
// those in the header, so paths match by file name if only one reference has
// it.
std::string ReplaceInXml(std::string_view xml, std::string_view tag,
                         std::string_view prefix, char terminator,
                         std::string_view old_path, std::string_view new_path,
                         bool unique_name) {
  // Paths have no quotes, so text and attributes are escaped in the same way.
  const auto escape = [](std::string_view text) {
    return internal::EscapeXmlAttribute(text);
  };
  const std::string old_full = FoldCase(escape(old_path));
  const std::string old_name = FoldCase(escape(FileName(old_path)));
  std::string out;
  std::size_t position = 0;
  std::size_t element = 0;
  while ((element = xml.find(tag, element)) != std::string_view::npos) {
    element += tag.size();
    const std::size_t next = std::min(xml.find('<', element), xml.size());
    const std::size_t start = xml.substr(0, next).find(prefix, element);
    if (start == std::string_view::npos) continue;
    const std::size_t begin = start + prefix.size();
    const std::size_t end = xml.find(terminator, begin);
    if (end == std::string_view::npos || end > next) continue;
    const std::string_view value = xml.substr(begin, end - begin);
    const bool match = unique_name ? FoldCase(FileName(value)) == old_name
                                   : FoldCase(value) == old_full;
    if (!match) continue;
    out += xml.substr(position, begin - position);
    out += escape(value.size() == FileName(value).size() ? FileName(new_path)
                                                         : new_path);
    position = end;
  }
  out += xml.substr(position);
  return out;
}

std::span<const uint8_t> AsBytes(std::string_view text) {
  return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

}  // namespace

Result<std::vector<std::string>> ReadReferences(const ContainerEditor& editor) {
  using References = Result<std::vector<std::string>>;
  const auto header = editor.ReadStream(kHeader);
  if (!header.ok()) return References::Err(header.error());
  std::vector<std::string> references;
  std::set<std::string> seen;
  for (StoredPath& path : FindModelPaths(header.value()))
    if (seen.insert(FoldCase(path.text)).second)
      references.push_back(std::move(path.text));
  return References::Ok(std::move(references));
}

Result<bool> ReplaceReference(ContainerEditor& editor,
                              std::string_view old_path,
                              std::string_view new_path) {
  if (!IsValidNewPath(new_path))
    return Result<bool>::Err("Invalid path of a part or assembly: " +
                             std::string(new_path));
  if (FoldCase(Extension(old_path)) != FoldCase(Extension(new_path)))
    return Result<bool>::Err("Old and new path have different extensions");
  const auto references = ReadReferences(editor);
  if (!references.ok()) return Result<bool>::Err(references.error());

  // Find the stored form of the old path.
  std::vector<std::string> matches;
  for (const std::string& path : references.value())
    if (FoldCase(path) == FoldCase(old_path)) matches.push_back(path);
  if (matches.empty())
    for (const std::string& path : references.value())
      if (FoldCase(FileName(path)) == FoldCase(FileName(old_path)))
        matches.push_back(path);
  if (matches.empty()) return Result<bool>::Ok(false);
  if (matches.size() > 1)
    return Result<bool>::Err("Several references have the file name: " +
                             std::string(FileName(old_path)));
  const std::string& stored_path = matches.front();
  const bool unique_name =
      std::count_if(references.value().begin(), references.value().end(),
                    [&](const std::string& path) {
                      return FoldCase(FileName(path)) ==
                             FoldCase(FileName(stored_path));
                    }) == 1;

  const auto header = editor.ReadStream(kHeader);
  if (!header.ok()) return Result<bool>::Err(header.error());
  const std::vector<uint8_t>& old_header = header.value();
  std::vector<uint8_t> new_header;
  const auto append = [&](std::size_t begin, std::size_t end) {
    new_header.insert(new_header.end(),
                      old_header.begin() + static_cast<std::ptrdiff_t>(begin),
                      old_header.begin() + static_cast<std::ptrdiff_t>(end));
  };
  std::size_t position = 0;
  for (const StoredPath& path : FindModelPaths(old_header)) {
    if (FoldCase(path.text) != FoldCase(stored_path)) continue;
    append(position, path.begin);
    AppendString(new_header, new_path);
    position = path.end;
  }
  append(position, old_header.size());

  // Prepare all streams before changing any of them.
  std::vector<std::pair<const char*, std::vector<uint8_t>>> edits;
  edits.emplace_back(kHeader, std::move(new_header));

  std::vector<uint8_t> replacements;
  if (editor.Contains(kReplacements)) {
    auto stream = editor.ReadStream(kReplacements);
    if (!stream.ok()) return Result<bool>::Err(stream.error());
    replacements = std::move(stream).value();
  }
  auto added = AddReplacement(replacements, stored_path, new_path);
  if (!added)
    return Result<bool>::Err("Unexpected structure in stream: " +
                             std::string(kReplacements));
  edits.emplace_back(kReplacements, std::move(*added));

  for (const char* name : {kComponentTree, kKeywords}) {
    if (!editor.Contains(name)) continue;
    const auto stream = editor.ReadStream(name);
    if (!stream.ok()) return Result<bool>::Err(stream.error());
    const std::string_view xml(
        reinterpret_cast<const char*>(stream.value().data()),
        stream.value().size());
    const std::string edited =
        name == kComponentTree
            ? ReplaceInXml(xml, "<swFile", " swPath=\"", '"', stored_path,
                           new_path, unique_name)
            : ReplaceInXml(xml, "<View ", ">", '<', stored_path, new_path,
                           unique_name);
    const auto bytes = AsBytes(edited);
    edits.emplace_back(name, std::vector<uint8_t>(bytes.begin(), bytes.end()));
  }

  for (const auto& [name, contents] : edits) {
    const auto stored = editor.SetStream(name, contents);
    if (!stored.ok()) return stored;
  }
  return Result<bool>::Ok(true);
}

}  // namespace openswx
