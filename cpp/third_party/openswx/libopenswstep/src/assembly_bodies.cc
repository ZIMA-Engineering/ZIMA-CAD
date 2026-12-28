// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "assembly_bodies.h"

#include <cstddef>
#include <string_view>
#include <utility>

namespace openswstep::internal {
namespace {
// Far more than the nesting depth of a real assembly. The limit keeps repeated
// references to one long list from exhausting the memory.
constexpr uint32_t kMaxDepth = 64;

void AppendUtf8(std::string& out, uint32_t code) {
  const auto put = [&](uint32_t byte) { out += static_cast<char>(byte); };
  if (code < 0x80) {
    put(code);
  } else if (code < 0x800) {
    put(0xc0 | code >> 6);
    put(0x80 | (code & 0x3f));
  } else if (code < 0x10000) {
    put(0xe0 | code >> 12);
    put(0x80 | (code >> 6 & 0x3f));
    put(0x80 | (code & 0x3f));
  } else {
    put(0xf0 | code >> 18);
    put(0x80 | (code >> 12 & 0x3f));
    put(0x80 | (code >> 6 & 0x3f));
    put(0x80 | (code & 0x3f));
  }
}

// The stream is an MFC archive. Classes and objects are numbered together in
// the order of their appearance, and an object can be a reference to an earlier
// one. The first error stops the reader; all later reads return empty values.
class Reader {
 public:
  explicit Reader(std::span<const uint8_t> data) : data_(data) {}

  std::optional<std::vector<ChangedBody>> Read() {
    Object("moAttachment_c", [&](Entry&) {
      Expect(4, 0);
      Object("suObArray", [&](Entry&) {
        for (auto count = Number(2); ok_ && count > 0; --count)
          Object("moComponentAttachment_c", [&](Entry&) { Component(); });
      });
    });
    if (!ok_ || position_ != data_.size()) return std::nullopt;
    return std::move(result_);
  }

 private:
  // A class (`object` is false) or an object with the part of its content that
  // later references need.
  struct Entry {
    std::string_view class_name;
    bool object = false;
    bool finished = false;
    std::vector<std::string> names;
  };

  void Skip(std::size_t size) {
    if (size > data_.size() - position_) ok_ = false;
    if (ok_) position_ += size;
  }
  uint32_t Number(std::size_t size) {
    const auto start = position_;
    Skip(size);
    uint32_t value = 0;
    if (ok_)
      for (std::size_t i = 0; i < size; ++i)
        value |= uint32_t{data_[start + i]} << (8 * i);
    return value;
  }
  void Expect(std::size_t size, uint32_t value) {
    if (Number(size) != value) ok_ = false;
  }
  std::string String() {
    Expect(3, 0xfffeff);
    std::size_t size = Number(1);
    if (size == 255) size = Number(2);
    const auto unit = [&] { return Number(2); };
    std::string text;
    if (size > (data_.size() - position_) / 2) ok_ = false;
    for (std::size_t i = 0; ok_ && i < size; ++i) {
      auto code = unit();
      if (code >= 0xd800 && code < 0xe000) {
        const auto low = ++i < size && code < 0xdc00 ? unit() : 0;
        if (low < 0xdc00 || low >= 0xe000) {
          ok_ = false;
          break;
        }
        code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
      }
      AppendUtf8(text, code);
    }
    return text;
  }
  // Reads an object of the class with `read`, or returns the names of an
  // earlier one.
  template <typename Function>
  std::vector<std::string> Object(std::string_view class_name, Function read,
                                  bool optional = false) {
    const auto tag = Number(2);
    if (!ok_ || (tag == 0 && optional)) return {};
    std::string_view found;
    if (tag == 0xffff) {
      Skip(2);  // schema number
      const auto size = Number(2);
      const auto start = position_;
      Skip(size);
      if (!ok_) return {};
      found = {reinterpret_cast<const char*>(data_.data()) + start, size};
      entries_.push_back({found, false, true, {}});
    } else {
      const std::size_t index = tag & 0x7fff;
      const bool is_class = (tag & 0x8000) != 0;
      if (index >= entries_.size() || entries_[index].object == is_class ||
          !entries_[index].finished) {
        ok_ = false;
        return {};
      }
      found = entries_[index].class_name;
      if (!is_class) {
        if (found != class_name) ok_ = false;
        return entries_[index].names;
      }
    }
    if (found != class_name) {
      ok_ = false;
      return {};
    }
    const auto index = entries_.size();
    entries_.push_back({found, true, false, {}});
    Entry entry;
    read(entry);
    entries_[index].names = entry.names;
    entries_[index].finished = true;
    return entry.names;
  }
  std::string Handle() {
    const auto names = Object("moCStringHandle_c", [&](Entry& entry) {
      entry.names.push_back(String());
    });
    return names.empty() ? std::string{} : names.front();
  }
  // Path and name of a document, its type and time.
  void Document() {
    Handle();
    Handle();
    Skip(7);
    for (int i = 0; i < 3; ++i) String();
  }
  void Feature(Entry& entry) {
    Document();
    Skip(1);
    String();
    Expect(4, 0xffffffff);
    Skip(5);
    entry.names.push_back(Handle());
    Expect(2, 0);
    Expect(4, 0xffffffff);
  }
  void Features(Entry& entry) {
    const auto count = Number(4);
    if (count > kMaxDepth) ok_ = false;
    for (uint32_t i = 0; ok_ && i < count; ++i)
      for (auto& name :
           Object("moExtFeature_c", [&](Entry& feature) { Feature(feature); }))
        entry.names.push_back(std::move(name));
  }
  void ReferenceChain(Entry& entry) {
    Expect(2, 0);
    entry.names =
        Object("moExtFeatureList_c", [&](Entry& list) { Features(list); });
    Skip(4);
    String();
    Expect(4, 0xffffffff);
  }
  void ComponentChain(Entry& entry) {
    Expect(2, 0);
    entry.names = Object("moReferenceChain_c",
                         [&](Entry& chain) { ReferenceChain(chain); });
    Skip(4);
  }
  void Position() {
    Object("moReplaceBodyPosition_c", [&](Entry&) { Skip(12); }, true);
  }
  void Component() {
    ChangedBody body;
    body.component = Object("moChainComponent_c",
                            [&](Entry& chain) { ComponentChain(chain); });
    Object("suObList", [&](Entry&) {
      for (auto count = Number(2); ok_ && count > 0; --count)
        Object("moExtObject_c", [&](Entry&) {
          Document();
          Skip(18);
          String();  // configuration
          Skip(16);
        });
    });
    const auto state = String();
    Skip(4);
    Position();
    Skip(14);
    body.stream = String();
    // Numbers of the body before and after the change.
    const auto pairs = Number(4);
    if (pairs == 0) ok_ = false;
    Expect(4, 0xffffffff);
    Skip(4);
    for (uint32_t i = 1; ok_ && i < pairs; ++i) Skip(8);
    Skip(4);
    Expect(4, 0xffffffff);
    Skip(8);
    for (auto count = Number(4); ok_ && count > 0; --count) {
      Skip(4);
      Object("suObArray", [&](Entry&) {
        for (auto size = Number(2); ok_ && size > 0; --size) Position();
      });
    }
    for (auto count = Number(4); ok_ && count > 0; --count)
      for (auto size = Number(4); ok_ && size > 0; --size) Skip(8);
    Expect(4, 0);
    if (body.component.empty() || body.stream.empty()) ok_ = false;
    if (ok_ && state != "__NullBody__") {
      if (!state.empty()) ok_ = false;
      result_.push_back(std::move(body));
    }
  }

  std::span<const uint8_t> data_;
  std::size_t position_ = 0;
  bool ok_ = true;
  std::vector<Entry> entries_{Entry{}};  // numbers start at one
  std::vector<ChangedBody> result_;
};
}  // namespace

std::optional<std::vector<ChangedBody>> ReadChangedBodies(
    std::span<const uint8_t> data) {
  return Reader(data).Read();
}
}  // namespace openswstep::internal
