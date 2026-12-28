// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/third_party_editor.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "internal/compound_file.h"
#include "internal/utf16.h"
#include "internal/xml_text.h"

namespace openswx {

// All stores are storages of one OLE2 compound file, which is stored in a
// stream behind its size as a 32-bit integer.

namespace {

using internal::CompoundEntry;

constexpr const char* kStores = "ThirdPtyStore/ThirdPtySTGStore";

Result<CompoundEntry> ReadStores(const ContainerEditor& editor) {
  if (!editor.Contains(kStores)) {
    CompoundEntry root;
    root.is_storage = true;
    return Result<CompoundEntry>::Ok(std::move(root));
  }
  const auto stream = editor.ReadStream(kStores);
  if (!stream.ok()) return Result<CompoundEntry>::Err(stream.error());
  const std::span<const uint8_t> data(stream.value());
  if (data.size() >= 4) {
    const uint32_t size = data[0] | data[1] << 8 | data[2] << 16 |
                          static_cast<uint32_t>(data[3]) << 24;
    if (size == data.size() - 4)
      if (auto root = internal::ReadCompoundFile(data.subspan(4)))
        return Result<CompoundEntry>::Ok(std::move(*root));
  }
  return Result<CompoundEntry>::Err("The third-party stores are damaged");
}

Result<bool> WriteStores(ContainerEditor& editor, const CompoundEntry& root) {
  const auto file = internal::WriteCompoundFile(root);
  if (!file) return Result<bool>::Err("The third-party stores are too large");
  std::vector<uint8_t> data;
  for (int shift = 0; shift < 32; shift += 8)
    data.push_back(static_cast<uint8_t>(file->size() >> shift));
  data.insert(data.end(), file->begin(), file->end());
  return editor.SetStream(kStores, data);
}

// Converts the name of a new storage or stream.
std::optional<std::u16string> ToEntryName(std::string_view name) {
  // Control characters are valid here, but not in XML.
  std::string printable(name);
  for (char& c : printable) {
    if (c == '\0') return std::nullopt;
    if (static_cast<unsigned char>(c) < 0x20) c = ' ';
  }
  if (!internal::IsXmlText(printable)) return std::nullopt;
  std::u16string units = internal::ToUtf16(name);
  if (units.empty() || units.size() > 31) return std::nullopt;
  for (const char16_t c : units)
    if (c >= 0xFF || c == u'/' || c == u'\\' || c == u':' || c == u'!')
      return std::nullopt;
  return units;
}

// Returns the position of the first child that does not precede the name.
std::vector<CompoundEntry>::iterator FindPosition(CompoundEntry& storage,
                                                  std::u16string_view name) {
  return std::find_if(storage.children.begin(), storage.children.end(),
                      [&](const CompoundEntry& child) {
                        return internal::CompareCompoundNames(child.name,
                                                              name) >= 0;
                      });
}

std::vector<CompoundEntry>::iterator FindChild(CompoundEntry& storage,
                                               std::u16string_view name) {
  return std::find_if(storage.children.begin(), storage.children.end(),
                      [&](const CompoundEntry& child) {
                        return internal::CompareCompoundNames(child.name,
                                                              name) == 0;
                      });
}

// Finds a store by name. Returns children.end() if there is none.
std::vector<CompoundEntry>::iterator FindStore(CompoundEntry& root,
                                               std::string_view name) {
  if (!internal::IsXmlText(name)) return root.children.end();
  const auto found = FindChild(root, internal::ToUtf16(name));
  return found != root.children.end() && found->is_storage
             ? found
             : root.children.end();
}

// Adds the entry for one key of a store. Returns false if the path is invalid
// or contradicts an earlier one.
bool AddPath(CompoundEntry& store, std::string_view path,
             const std::vector<uint8_t>& data) {
  CompoundEntry* storage = &store;
  while (true) {
    const std::size_t slash = path.find('/');
    const bool is_storage = slash != std::string_view::npos;
    const auto name = ToEntryName(path.substr(0, slash));
    if (!name) return false;
    auto position = FindPosition(*storage, *name);
    const bool exists =
        position != storage->children.end() &&
        internal::CompareCompoundNames(position->name, *name) == 0;
    if (exists) {
      if (!is_storage || !position->is_storage || position->name != *name)
        return false;
    } else {
      CompoundEntry entry;
      entry.name = *name;
      entry.is_storage = is_storage;
      if (!is_storage) entry.data = data;
      position = storage->children.insert(position, std::move(entry));
    }
    if (!is_storage) return true;
    path.remove_prefix(slash + 1);
    if (path.empty()) return data.empty();
    storage = &*position;
  }
}

// Returns false if two paths are equal, which only occurs in damaged files.
bool CollectPaths(const CompoundEntry& storage, const std::string& prefix,
                  ThirdPartyStore& out) {
  for (const CompoundEntry& child : storage.children) {
    std::string path = prefix + internal::ToUtf8(child.name);
    if (!child.is_storage) {
      if (!out.emplace(std::move(path), child.data).second) return false;
      continue;
    }
    path += '/';
    if (child.children.empty()) {
      if (!out.emplace(std::move(path), std::vector<uint8_t>()).second)
        return false;
    } else if (!CollectPaths(child, path, out)) {
      return false;
    }
  }
  return true;
}

}  // namespace

Result<std::vector<std::string>> ReadThirdPartyStoreNames(
    const ContainerEditor& editor) {
  using Names = Result<std::vector<std::string>>;
  const auto root = ReadStores(editor);
  if (!root.ok()) return Names::Err(root.error());
  std::vector<std::string> names;
  for (const CompoundEntry& store : root.value().children)
    if (store.is_storage) names.push_back(internal::ToUtf8(store.name));
  return Names::Ok(std::move(names));
}

Result<ThirdPartyStore> ReadThirdPartyStore(const ContainerEditor& editor,
                                            std::string_view name) {
  auto stores = ReadStores(editor);
  if (!stores.ok()) return Result<ThirdPartyStore>::Err(stores.error());
  CompoundEntry root = std::move(stores).value();
  const auto store = FindStore(root, name);
  if (store == root.children.end())
    return Result<ThirdPartyStore>::Err("No such third-party store: " +
                                        std::string(name));
  ThirdPartyStore contents;
  if (!CollectPaths(*store, "", contents))
    return Result<ThirdPartyStore>::Err("The third-party stores are damaged");
  return Result<ThirdPartyStore>::Ok(std::move(contents));
}

Result<bool> SetThirdPartyStore(ContainerEditor& editor, std::string_view name,
                                const ThirdPartyStore& contents) {
  CompoundEntry store;
  store.is_storage = true;
  for (const auto& [path, data] : contents)
    if (!AddPath(store, path, data))
      return Result<bool>::Err("Invalid path in third-party store: " + path);

  auto stores = ReadStores(editor);
  if (!stores.ok()) return Result<bool>::Err(stores.error());
  CompoundEntry root = std::move(stores).value();
  const auto existing = FindStore(root, name);
  const bool replaced = existing != root.children.end();
  if (replaced) {
    existing->children = std::move(store.children);
  } else {
    const auto new_name = ToEntryName(name);
    if (!new_name || FindChild(root, *new_name) != root.children.end())
      return Result<bool>::Err("Invalid name of a third-party store: " +
                               std::string(name));
    store.name = *new_name;
    root.children.insert(FindPosition(root, *new_name), std::move(store));
  }
  const auto written = WriteStores(editor, root);
  if (!written.ok()) return written;
  return Result<bool>::Ok(replaced);
}

Result<bool> RemoveThirdPartyStore(ContainerEditor& editor,
                                   std::string_view name) {
  auto stores = ReadStores(editor);
  if (!stores.ok()) return Result<bool>::Err(stores.error());
  CompoundEntry root = std::move(stores).value();
  const auto store = FindStore(root, name);
  if (store == root.children.end()) return Result<bool>::Ok(false);
  root.children.erase(store);
  const auto written = WriteStores(editor, root);
  if (!written.ok()) return written;
  return Result<bool>::Ok(true);
}

}  // namespace openswx
