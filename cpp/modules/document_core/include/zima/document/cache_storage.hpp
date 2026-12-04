#pragma once
#include <nlohmann/json_fwd.hpp>
#include <memory>
#include <string>
#include <vector>
namespace zima::document {
using CacheStorageSharedStrings =
    std::vector<std::shared_ptr<const std::string>>;
using CacheStorageSharedArrays =
    std::vector<std::shared_ptr<const nlohmann::json>>;
// File-local, lossless sharing of identical JSON blocks, with adaptive lossless
// compression. No external files, topology changes or geometry calculation.
[[nodiscard]] nlohmann::json pack_cache_storage(const nlohmann::json& value);
// Consume an exclusively owned temporary with identical bytes/block order.
// Calculated model packets themselves are never moved into this function.
[[nodiscard]] nlohmann::json pack_cache_storage(nlohmann::json&& value);
[[nodiscard]] nlohmann::json unpack_cache_storage(const nlohmann::json& storage);
// Consume parsed storage, expanding shared blocks once and moving their final use.
[[nodiscard]] nlohmann::json unpack_cache_storage(nlohmann::json&& storage);
// Part loading can retain pooled large strings and resolve them directly into
// immutable native packets. Compound JSON is still expanded and validated;
// only exact pooled strings remain as their already-validated references.
[[nodiscard]] nlohmann::json unpack_cache_storage(
    nlohmann::json&& storage, CacheStorageSharedStrings* shared_strings,
    CacheStorageSharedArrays* shared_arrays = nullptr);
// Optional file-local read optimization for declared Body packet array fields.
// Other consumers retain ordinary expanded JSON. The pool is immutable and is
// never persisted; all reachable references are validated before sharing.
[[nodiscard]] const nlohmann::json& resolve_cache_array(
    const nlohmann::json& value, const CacheStorageSharedArrays* shared_arrays);
// Exact stored-value identity, including signed zero and numeric encoding.
// Unresolved references may be compared only within the same immutable pool.
[[nodiscard]] bool same_cache_value(
    const nlohmann::json& left, const nlohmann::json& right);
}
