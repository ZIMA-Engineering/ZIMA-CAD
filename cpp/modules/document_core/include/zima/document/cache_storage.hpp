#pragma once
#include <nlohmann/json_fwd.hpp>
#include <memory>
#include <functional>
#include <string>
#include <vector>
namespace zima::kernel { struct ExactSurfaceGeometry; }
namespace zima::document {
// Save-local immutable inputs. A source is serialized and packed once, when
// first reached in ordinary traversal order. Handles are transient and must
// never leave pack_cache_storage; the resulting native bytes are unchanged.
// Registration is thread-safe. Finish all registration before packing. One
// identity must always denote the same immutable value and serialization.
class CacheStorageSources {
public:
    CacheStorageSources();
    ~CacheStorageSources();
    [[nodiscard]] nlohmann::json add(std::shared_ptr<const void> identity,
        std::function<nlohmann::json()> serialize);
    // Equal loaded surfaces need not share an address. Compare their complete
    // immutable definitions before constructing another expanded JSON tree.
    [[nodiscard]] nlohmann::json add_exact_surface(
        std::shared_ptr<const kernel::ExactSurfaceGeometry> surface);
    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] nlohmann::json serialize(std::size_t index) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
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
[[nodiscard]] nlohmann::json pack_cache_storage(
    nlohmann::json&& value, const CacheStorageSources* sources);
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
