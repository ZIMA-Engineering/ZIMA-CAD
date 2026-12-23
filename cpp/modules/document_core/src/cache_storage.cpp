#include <zima/document/compressed_block.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/kernel/exact_surface_json.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <mutex>
#include <optional>
#include <limits>
// Storage compression is compiled here so Part and Assembly use one codec.
#include "cache_json_parser.hpp"
#include "cache_compression.inc"

namespace zima::document {
std::string encode_native_block(std::string_view bytes) {
    if(bytes.empty()||bytes.size()>native_block_size)invalid_compressed_cache();
    return cache_base64_encode(cache_zstd_compress(bytes,3));
}
std::string decode_native_block(std::string_view encoded,std::size_t bytes) {
    if(!bytes||bytes>native_block_size||encoded.size()>4*((ZSTD_compressBound(bytes)+2)/3))
        invalid_compressed_cache();
    return cache_zstd_decompress(cache_base64_decode(encoded),bytes);
}
namespace {
using Json = nlohmann::json;
constexpr auto reference_key = "$zima_cache";
constexpr std::size_t minimum_block_size = 1024;
constexpr std::size_t maximum_depth = 256;
constexpr std::uint64_t source_subtype = 0x5a494d4153524345ULL;

Json source_token(std::size_t index) {
    std::vector<std::uint8_t> bytes(8);
    for (std::size_t i = 0; i != 8; ++i)
        bytes[i] = static_cast<std::uint8_t>(std::uint64_t(index) >> (8 * i));
    return Json::binary(std::move(bytes), source_subtype);
}

std::optional<std::size_t> source_index(const Json& value) {
    if (!value.is_binary() || !value.get_binary().has_subtype() ||
            value.get_binary().subtype() != source_subtype) return {};
    const auto& bytes = value.get_binary();
    if (bytes.size() != 8) throw std::runtime_error("Invalid cache reference");
    std::uint64_t index{};
    for (std::size_t i = 0; i != 8; ++i) index |= std::uint64_t(bytes[i]) << (8 * i);
    if (index > std::numeric_limits<std::size_t>::max())
        throw std::runtime_error("Invalid cache reference");
    return static_cast<std::size_t>(index);
}

std::size_t source_height(const Json& value, std::size_t depth = 0) {
    if (depth > maximum_depth) throw std::runtime_error("Cache nesting is too deep");
    if (source_index(value)) throw std::runtime_error("Invalid cache reference");
    std::size_t height{};
    if (value.is_structured()) for (const auto& child : value)
        height = std::max(height, 1 + source_height(child, depth + 1));
    return height;
}

// Cache block identity is the exact JSON text produced by nlohmann::json.
// Building that complete text for every parent block made packing a large
// history quadratic: each successively larger Body packet serialized all of
// its children again merely to use the string as a hash-table key.  Keep the
// identical block threshold and equality, but calculate a compact recursive
// fingerprint first and compare only the few blocks in its collision bucket.
// Leaf hashing mirrors nlohmann's serialized equality without allocating one
// tiny dump string per coordinate.  That distinction matters for native BRep
// packets containing millions of numeric leaves.  Finite doubles are emitted
// with a shortest round-trip representation, so their bit pattern (including
// signed zero) is the exact identity; non-finite values serialize as null.
constexpr std::uint64_t fingerprint_offset = 1469598103934665603ULL;
constexpr std::uint64_t fingerprint_prime = 1099511628211ULL;

void fingerprint_bytes(std::uint64_t& value, std::string_view bytes) {
    for (const unsigned char byte : bytes) {
        value ^= byte;
        value *= fingerprint_prime;
    }
}

void fingerprint_size(std::uint64_t& value, std::size_t size) {
    for (std::size_t index = 0; index < sizeof(size); ++index) {
        value ^= static_cast<unsigned char>(size >> (index * 8));
        value *= fingerprint_prime;
    }
}

void fingerprint_u64(std::uint64_t& value, std::uint64_t number) {
    for (std::size_t index = 0; index < sizeof(number); ++index) {
        value ^= static_cast<unsigned char>(number >> (index * 8));
        value *= fingerprint_prime;
    }
}

std::uint64_t large_string_fingerprint(std::string_view bytes) {
    // Large BRep/base64 packets dominate save time. Hash eight bytes per step;
    // exact string equality below remains authoritative for every collision.
    std::uint64_t result=0x9e3779b97f4a7c15ULL^static_cast<std::uint64_t>(bytes.size());
    const auto* data=reinterpret_cast<const unsigned char*>(bytes.data());
    std::size_t remaining=bytes.size();
    while(remaining>=sizeof(std::uint64_t)) {
        std::uint64_t word{};std::memcpy(&word,data,sizeof(word));
        word^=word>>23;word*=0x2127599bf4325c37ULL;word^=word>>47;
        result^=word;result=(result<<27|result>>37)*0x3c79ac492ba7b653ULL+0x1c69b3f74ac4ae35ULL;
        data+=sizeof(word);remaining-=sizeof(word);
    }
    std::uint64_t tail{};
    if(remaining)std::memcpy(&tail,data,remaining);
    result^=tail;result^=result>>33;result*=0xff51afd7ed558ccdULL;
    result^=result>>33;result*=0xc4ceb9fe1a85ec53ULL;result^=result>>33;
    return result;
}

bool serialized_null(const Json& value) {
    return value.is_null() || (value.is_number_float() &&
        !std::isfinite(value.get<Json::number_float_t>()));
}

void fingerprint_leaf(std::uint64_t& result, const Json& value) {
    const auto append = [&](std::string_view bytes) { fingerprint_bytes(result, bytes); };
    if (serialized_null(value)) {
        append("null");
    } else if (value.is_boolean()) {
        append(value.get<bool>() ? "true" : "false");
    } else if (value.is_string()) {
        append("string");
        const auto& text = value.get_ref<const Json::string_t&>();
        fingerprint_size(result, text.size());
        append(text);
    } else if (value.is_number_unsigned()) {
        append("uint");
        fingerprint_u64(result, value.get<Json::number_unsigned_t>());
    } else if (value.is_number_integer()) {
        const auto number = value.get<Json::number_integer_t>();
        if (number >= 0) {
            append("uint");
            fingerprint_u64(result, static_cast<std::uint64_t>(number));
        } else {
            append("int");
            fingerprint_u64(result, static_cast<std::uint64_t>(number));
        }
    } else if (value.is_number_float()) {
        append("float");
        const auto number = value.get<Json::number_float_t>();
        static_assert(sizeof(number) == sizeof(std::uint64_t));
        std::uint64_t bits{};
        std::memcpy(&bits, &number, sizeof(bits));
        fingerprint_u64(result, bits);
    } else {
        // Binary/discarded values are not part of the native document schema.
        // Retain the library's exact representation if one reaches this path.
        const auto text = value.dump();
        append("other"); fingerprint_size(result, text.size()); append(text);
    }
}

std::uint64_t exact_json_fingerprint(const Json& value) {
    std::uint64_t result = fingerprint_offset;
    const auto append = [&](std::string_view bytes) { fingerprint_bytes(result, bytes); };
    if (value.is_object()) {
        append("object"); fingerprint_size(result, value.size());
        for (auto item = value.begin(); item != value.end(); ++item) {
            fingerprint_size(result, item.key().size()); append(item.key());
            const auto child = exact_json_fingerprint(item.value());
            fingerprint_bytes(result, std::string_view(
                reinterpret_cast<const char*>(&child), sizeof(child)));
        }
    } else if (value.is_array()) {
        append("array"); fingerprint_size(result, value.size());
        for (const auto& child_value : value) {
            const auto child = exact_json_fingerprint(child_value);
            fingerprint_bytes(result, std::string_view(
                reinterpret_cast<const char*>(&child), sizeof(child)));
        }
    } else {
        append("leaf");
        fingerprint_leaf(result, value);
    }
    return result;
}

bool exact_json_text_equal(const Json& left, const Json& right) {
    if (left.is_object() != right.is_object() ||
        left.is_array() != right.is_array()) return false;
    if (left.is_object()) {
        if (left.size() != right.size()) return false;
        auto a = left.begin(), b = right.begin();
        for (; a != left.end(); ++a, ++b)
            if (a.key() != b.key() ||
                !exact_json_text_equal(a.value(), b.value())) return false;
        return true;
    }
    if (left.is_array()) {
        if (left.size() != right.size()) return false;
        for (std::size_t index = 0; index < left.size(); ++index)
            if (!exact_json_text_equal(left[index], right[index])) return false;
        return true;
    }
    if (serialized_null(left) || serialized_null(right))
        return serialized_null(left) && serialized_null(right);
    if (left.is_boolean() || right.is_boolean())
        return left.is_boolean() && right.is_boolean() && left.get<bool>() == right.get<bool>();
    if (left.is_string() || right.is_string())
        return left.is_string() && right.is_string() &&
            left.get_ref<const Json::string_t&>() == right.get_ref<const Json::string_t&>();
    const auto left_integral = left.is_number_integer() || left.is_number_unsigned();
    const auto right_integral = right.is_number_integer() || right.is_number_unsigned();
    if (left_integral || right_integral) {
        if (!left_integral || !right_integral) return false;
        const auto negative = [](const Json& value) {
            return value.is_number_integer() &&
                value.get<Json::number_integer_t>() < 0;
        };
        if (negative(left) != negative(right)) return false;
        if (negative(left))
            return left.get<Json::number_integer_t>() == right.get<Json::number_integer_t>();
        const auto nonnegative = [](const Json& value) {
            return value.is_number_unsigned()
                ? value.get<Json::number_unsigned_t>()
                : static_cast<Json::number_unsigned_t>(value.get<Json::number_integer_t>());
        };
        return nonnegative(left) == nonnegative(right);
    }
    if (left.is_number_float() || right.is_number_float()) {
        if (!left.is_number_float() || !right.is_number_float()) return false;
        const auto a = left.get<Json::number_float_t>();
        const auto b = right.get<Json::number_float_t>();
        std::uint64_t a_bits{}, b_bits{};
        std::memcpy(&a_bits, &a, sizeof(a_bits));
        std::memcpy(&b_bits, &b, sizeof(b_bits));
        return a_bits == b_bits;
    }
    return left.dump() == right.dump();
}

std::size_t capped_size_add(std::size_t value, std::size_t addition) {
    if (value >= minimum_block_size ||
        addition >= minimum_block_size - value) return minimum_block_size;
    return value + addition;
}

std::size_t decimal_digits(std::size_t value) {
    std::size_t result = 1;
    while (value >= 10) { value /= 10; ++result; }
    return result;
}

std::size_t serialized_string_size(std::string_view value) {
    std::size_t result = 2;
    for (const unsigned char byte : value) {
        const std::size_t count = byte < 0x20
            ? ((byte == '\b' || byte == '\t' || byte == '\n' ||
                byte == '\f' || byte == '\r') ? 2 : 6)
            : (byte == '"' || byte == '\\') ? 2 : 1;
        result = capped_size_add(result, count);
        if (result == minimum_block_size) break;
    }
    return result;
}

// Exact supports and trim splines recur in display references, kernel bindings
// and history. Find a small set of possible matches before encoding all their
// coordinates again. This bounded sample is only a lookup hint: the complete
// expanded JSON, including signed zero and every trim, is compared below.
void sample_geometry(std::uint64_t& hash, const Json& value,
        std::size_t& budget, std::size_t depth = 0) {
    if (!budget || depth > 8) return;
    --budget;
    fingerprint_size(hash, static_cast<std::size_t>(value.type()));
    if (value.is_array()) {
        fingerprint_size(hash, value.size());
        if (!value.empty()) {
            sample_geometry(hash, value.front(), budget, depth + 1);
            if (value.size() > 2)
                sample_geometry(hash, value[value.size() / 2], budget, depth + 1);
            if (value.size() > 1)
                sample_geometry(hash, value.back(), budget, depth + 1);
        }
    } else if (value.is_object()) {
        fingerprint_size(hash, value.size());
        for (auto item = value.begin(); item != value.end() && budget; ++item) {
            fingerprint_bytes(hash, item.key());
            sample_geometry(hash, item.value(), budget, depth + 1);
        }
    } else if (value.is_string()) {
        const auto& text = value.get_ref<const Json::string_t&>();
        fingerprint_size(hash, text.size());
        fingerprint_bytes(hash, std::string_view(text).substr(0, 64));
    } else fingerprint_leaf(hash, value);
}

std::optional<std::uint64_t> geometry_hint(const Json& value) {
    if (!value.is_object()) return {};
    const auto poles = value.find("poles");
    const bool spline = poles != value.end() && poles->is_array() &&
        poles->size() >= 8 && value.contains("weights");
    const bool surface = value.contains("domain") && value.contains("support") &&
        value.contains("trims");
    if (!spline && !surface) return {};
    auto hash = fingerprint_offset;
    std::size_t budget = 96;
    sample_geometry(hash, value, budget);
    return hash;
}

class Writer {
public:
    struct Encoded {
        Json value;
        std::size_t serialized_size{};
    };
    struct Timings {
        double string_lookup_ms{};
        double fingerprint_ms{};
        double equality_ms{};
        std::size_t large_strings{};
        std::size_t compound_blocks{};
        std::size_t equality_checks{};
        std::size_t body_checks{}, body_hits{};
        double body_comparison_ms{};
        std::size_t deferred_conversions{}, deferred_hits{};
        std::size_t equivalent_sources{};
    } timings;
    Json values = Json::array();
    explicit Writer(const CacheStorageSources* sources = nullptr)
        : sources_(sources), encoded_sources_(sources ? sources->size() : 0) {}
    template<class Source>
    Json encode(Source&& source, std::size_t depth = 0) {
        return encode_node(std::forward<Source>(source), depth).value;
    }
private:
    std::size_t serialized_leaf_size(const Json& value) {
        if (value.is_string())
            return serialized_string_size(value.get_ref<const Json::string_t&>());
        // Use the very same serializer/options as json::dump(), retaining its
        // exact numeric text and pooling threshold. A large native packet has
        // millions of numeric leaves: constructing a serializer for each one
        // repeatedly allocates its indentation buffer and queries the locale.
        // The scratch output and serializer belong only to this Writer.
        leaf_text_.clear();
        leaf_serializer_.dump(value,false,false,0);
        return std::min(minimum_block_size,leaf_text_.size());
    }

    bool same_expanded_source(const Json& source,const Json& encoded,std::size_t depth,
            bool allow_deferred = true) const {
        if(depth>maximum_depth)throw std::runtime_error("Cache nesting is too deep");
        if (const auto index = source_index(source)) {
            if (!allow_deferred || !sources_ || *index >= encoded_sources_.size())
                throw std::runtime_error("Invalid cache reference");
            if (const auto& cached = encoded_sources_[*index]) {
                if (depth + cached->height > maximum_depth)
                    throw std::runtime_error("Cache nesting is too deep");
                // Both values use this Writer's one canonical block table.
                return exact_json_text_equal(cached->encoded.value, encoded);
            }
            // Do not construct an as-yet unused value merely for speculative
            // Body reuse. Ordinary encoding will prepare and validate it once.
            return false;
        }
        if(source.is_object()&&source.contains(reference_key))
            throw std::runtime_error("Reserved cache reference key in source data");
        if(encoded.is_object()&&encoded.contains(reference_key))
            return same_expanded_source(source,values.at(encoded.at(reference_key).get<std::size_t>()),depth,allow_deferred);
        if(source.is_object()!=encoded.is_object()||source.is_array()!=encoded.is_array())return false;
        if(source.is_object()) {
            if(source.size()!=encoded.size())return false;
            auto a=source.begin(),b=encoded.begin();
            for(;a!=source.end();++a,++b)
                if(a.key()!=b.key()||!same_expanded_source(a.value(),b.value(),depth+1,allow_deferred))return false;
            return true;
        }
        if(source.is_array()) {
            if(source.size()!=encoded.size())return false;
            for(std::size_t index=0;index<source.size();++index)
                if(!same_expanded_source(source[index],encoded[index],depth+1,allow_deferred))return false;
            return true;
        }
        return exact_json_text_equal(source,encoded);
    }

    Encoded reference(std::size_t index) const {
        // {"$zima_cache":N}: braces, quoted key, colon and decimal index.
        return {Json{{reference_key, index}}, 16 + decimal_digits(index)};
    }

    template<class Source>
    Encoded encode_node(Source&& source, std::size_t depth) {
        if (depth > maximum_depth) throw std::runtime_error("Cache nesting is too deep");
        if (const auto index = source_index(source)) {
            if (!sources_ || *index >= encoded_sources_.size())
                throw std::runtime_error("Invalid cache reference");
            auto& cached = encoded_sources_[*index];
            if (!cached) {
                if (profile_) ++timings.deferred_conversions;
                auto input = sources_->serialize(*index);
                const auto hint = geometry_hint(input);
                if (hint) if (const auto found = equivalent_sources_.find(*hint);
                        found != equivalent_sources_.end()) {
                    for (const auto& known : found->second) {
                        if (same_expanded_source(input,known.encoded.value,depth,false)) {
                            cached = known;
                            if (profile_) ++timings.equivalent_sources;
                            return cached->encoded;
                        }
                    }
                }
                const auto height = source_height(input);
                if (depth + height > maximum_depth)
                    throw std::runtime_error("Cache nesting is too deep");
                cached = EncodedSource{encode_node(std::move(input), depth), height};
                if (hint) {
                    auto& bucket = equivalent_sources_[*hint];
                    if (bucket.size() < 4) bucket.push_back(*cached);
                }
            } else {
                if (profile_) ++timings.deferred_hits;
                if (depth + cached->height > maximum_depth)
                    throw std::runtime_error("Cache nesting is too deep");
            }
            return cached->encoded;
        }
        if (source.is_object() && source.contains(reference_key))
            throw std::runtime_error("Reserved cache reference key in source data");
        // Final Parts repeat immutable Body packets in outputs and history.
        // A fingerprint is only a lookup hint: compare every original field
        // against the existing lossless DAG before reusing its reference. This
        // avoids encoding and immediately discarding the same subtree again.
        std::string body_key;
        if(source.is_object()) {
            const auto key=source.find("source_fingerprint");
            if(key!=source.end()&&key->is_string()&&source.contains("viewer_binary_encoding")&&
                    source.contains("kernel_shape")&&source.contains("original_references"))
                body_key=key->template get<std::string>();
        }
        if(!body_key.empty())if(const auto found=body_indices_.find(body_key);found!=body_indices_.end())
            for(const auto index:found->second) {
                const auto started=profile_?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
                const bool equal=same_expanded_source(source,values.at(index),depth);
                if(profile_) {
                    ++timings.body_checks;
                    timings.body_comparison_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
                }
                if(equal) {
                    if(profile_)++timings.body_hits;
                    return reference(index);
                }
            }
        const auto pooled_reference=[&](std::size_t index) {
            if(!body_key.empty())body_indices_[body_key].push_back(index);
            return reference(index);
        };
        // Build children directly: copying a whole subtree here would copy it
        // again at every nested level before replacing each copied child.
        Json encoded;
        std::size_t serialized_size{};
        if constexpr(!std::is_lvalue_reference_v<Source>) {
            // A save owns this transient JSON tree. Reuse its allocations and
            // move pooled blocks out of it as we traverse, instead of building
            // a second complete tree and later destroying the first one.
            encoded=std::move(source);
            if(encoded.is_array()) {
                auto& items=encoded.get_ref<Json::array_t&>();
                if(!items.empty()&&depth==maximum_depth)
                    throw std::runtime_error("Cache nesting is too deep");
                // Brackets, separators and one byte per item already cost
                // 2*N+1 bytes. Once pooled, numeric leaves need no sizing
                // or moves. Nested blocks still enter the pool in order.
                serialized_size=items.size()>=minimum_block_size/2?minimum_block_size:2;
                bool first=true;
                for(auto& item:items) {
                    if(!first)serialized_size=capped_size_add(serialized_size,1);
                    first=false;
                    if(item.is_number()) {
                        if(serialized_size<minimum_block_size)
                            serialized_size=capped_size_add(serialized_size,serialized_leaf_size(item));
                        continue;
                    }
                    auto child=encode_node(std::move(item),depth+1);
                    item=std::move(child.value);
                    serialized_size=capped_size_add(serialized_size,child.serialized_size);
                }
            } else if(encoded.is_object()) {
                serialized_size=2;bool first=true;
                for(auto item=encoded.begin();item!=encoded.end();++item) {
                    auto child=encode_node(std::move(item.value()),depth+1);
                    item.value()=std::move(child.value);
                    if(!first)serialized_size=capped_size_add(serialized_size,1);
                    first=false;
                    serialized_size=capped_size_add(serialized_size,serialized_string_size(item.key()));
                    serialized_size=capped_size_add(serialized_size,1);
                    serialized_size=capped_size_add(serialized_size,child.serialized_size);
                }
            } else serialized_size=serialized_leaf_size(encoded);
        } else if (source.is_object()) {
            encoded = Json::object();
            serialized_size=2;bool first=true;
            for (auto it = source.begin(); it != source.end(); ++it) {
                auto child=encode_node(it.value(),depth+1);
                encoded[it.key()]=std::move(child.value);
                if(!first)serialized_size=capped_size_add(serialized_size,1);
                first=false;
                serialized_size=capped_size_add(serialized_size,serialized_string_size(it.key()));
                serialized_size=capped_size_add(serialized_size,1);
                serialized_size=capped_size_add(serialized_size,child.serialized_size);
            }
        } else if (source.is_array()) {
            encoded = Json::array();
            encoded.get_ref<Json::array_t&>().reserve(source.size());
            serialized_size=2;
            for (const auto& value : source) {
                auto child=encode_node(value,depth+1);
                if(!encoded.empty())serialized_size=capped_size_add(serialized_size,1);
                serialized_size=capped_size_add(serialized_size,child.serialized_size);
                encoded.push_back(std::move(child.value));
            }
        } else { encoded = source; serialized_size=serialized_leaf_size(encoded); }
        // Pool large leaves and repeated compound blocks after their children.
        // Full serialized equality resolves hash collisions; a hash alone never
        // decides that two geometries or occurrence records are identical.
        if (!encoded.is_structured() && !encoded.is_string()) return {std::move(encoded),serialized_size};
        if(encoded.is_string() && encoded.get_ref<const Json::string_t&>().size()>=4096) {
            // Large archives/binary packets are already owned by the pool.
            // Index their immutable bytes there, rather than retaining another
            // full escaped copy as a hash-table key. A raw string this large
            // always exceeds the pooling threshold. Exact duplicates have
            // already passed UTF-8 validation; validate each distinct value.
            const auto& bytes=encoded.get_ref<const Json::string_t&>();
            const auto lookup_started=profile_?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
            const auto fingerprint=large_string_fingerprint(bytes);
            const auto found=string_indices.find(fingerprint);
            if(profile_) {
                timings.string_lookup_ms+=std::chrono::duration<double,std::milli>(
                    std::chrono::steady_clock::now()-lookup_started).count();
                ++timings.large_strings;
            }
            if(found!=string_indices.end())
                for(const auto index:found->second)
                    if(values.at(index).get_ref<const Json::string_t&>()==bytes)
                        return reference(index);
            // Native BReps and base64 buffers are ASCII. Their bytes already
            // prove UTF-8 validity; avoid allocating an escaped copy merely
            // to validate them. Non-ASCII input keeps the established check.
            if(std::any_of(bytes.begin(),bytes.end(),[](unsigned char byte){return byte>=128;}))
                static_cast<void>(encoded.dump());
            const auto index=values.size();
            values.push_back(std::move(encoded));
            // Moving a json (including array growth) retains its separately
            // allocated string. These views live only as long as this Writer.
            string_indices[fingerprint].push_back(index);
            return reference(index);
        }
        if (serialized_size < minimum_block_size)
            return {std::move(encoded),serialized_size};
        if(profile_)++timings.compound_blocks;
        const auto fingerprint_started=profile_?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
        const auto fingerprint = exact_json_fingerprint(encoded);
        if(profile_)timings.fingerprint_ms+=std::chrono::duration<double,std::milli>(
            std::chrono::steady_clock::now()-fingerprint_started).count();
        if (const auto found = indices.find(fingerprint);
            found != indices.end()) {
            for (const auto index : found->second) {
                const auto equality_started=profile_?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
                const auto equal=exact_json_text_equal(encoded,values.at(index));
                if(profile_) {
                    timings.equality_ms+=std::chrono::duration<double,std::milli>(
                        std::chrono::steady_clock::now()-equality_started).count();
                    ++timings.equality_checks;
                }
                if (equal)
                    return pooled_reference(index);
            }
        }
        const auto index = values.size();
        indices[fingerprint].push_back(index);
        values.push_back(std::move(encoded));
        return pooled_reference(index);
    }
    std::string leaf_text_;
    nlohmann::detail::serializer<Json> leaf_serializer_{
        nlohmann::detail::output_adapter<char>(leaf_text_),' '};
    bool profile_=std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")!=nullptr;
    std::unordered_map<std::string,std::vector<std::size_t>> body_indices_;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> indices;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> string_indices;
    struct EncodedSource { Encoded encoded; std::size_t height; };
    const CacheStorageSources* sources_{};
    std::vector<std::optional<EncodedSource>> encoded_sources_;
    std::unordered_map<std::uint64_t,std::vector<EncodedSource>> equivalent_sources_;
};

#include "cache_body_array_slots.inc"

class Reader {
public:
    explicit Reader(Json& values, CacheStorageSharedStrings* shared_strings = nullptr,
            CacheStorageSharedArrays* shared_arrays = nullptr)
        : values_(values), uses_(values.size()),
        heights_(values.size(), unknown_height),
        profile_(std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")!=nullptr),
        shared_strings_(shared_strings), shared_arrays_(shared_arrays) {
        if(!shared_strings_)return;
        shared_strings_->resize(values_.size());
        for(std::size_t index=0;index<values_.size();++index) {
            auto& value=values_.at(index);
            if(value.is_string())(*shared_strings_)[index]=
                std::make_shared<const std::string>(
                    std::move(value.get_ref<Json::string_t&>()));
        }
    }

    Json read(Json& root) {
        // Validate the reachable DAG before consuming it. Track subtree height,
        // so reuse cannot bypass the original expanded-tree nesting limit.
        const auto started=profile_?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
        inspect(root, values_.size(), 0);
        if (shared_arrays_) {
            shared_arrays_->clear(); shared_arrays_->resize(values_.size());
            const auto slots = body_array_slots(root, values_);
            shared_array_indices_.resize(values_.size());
            for (std::size_t index = 0; index < values_.size(); ++index)
                shared_array_indices_[index] = values_.at(index).is_array();
            for (const auto& [slot, index] : reference_slots_)
                if (!slots.contains(slot)) shared_array_indices_[index] = false;
        }
        const auto inspected=profile_?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
        // Inspection records only reference slots, in descendant-first order.
        // Expand each slot once instead of traversing every literal node again.
        // A pool block's slots precede its first consumer, so all pointers into
        // it have been consumed before its final-use move can transfer storage.
        for(const auto& [slot,index]:reference_slots_)consume(*slot,index);
        auto result=std::move(root);
        if(profile_) {
            const auto finished=std::chrono::steady_clock::now();
            std::fprintf(stderr,"Native IO cache reader inspect: %.3f ms; consume: %.3f ms; values=%zu; copies=%zu (strings=%zu/%zu bytes, compounds=%zu); moves=%zu; shared-string references=%zu/%zu bytes\n",
                std::chrono::duration<double,std::milli>(inspected-started).count(),
                std::chrono::duration<double,std::milli>(finished-inspected).count(),values_.size(),
                copied_references_,copied_strings_,copied_string_bytes_,copied_compounds_,moved_references_,
                shared_string_references_,shared_string_bytes_);
        }
        return result;
    }
private:
    static constexpr std::size_t unknown_height=maximum_depth+1;
    Json& values_;
    std::vector<std::size_t> uses_, heights_;
    std::vector<std::pair<Json*,std::size_t>> reference_slots_;
    bool profile_{};
    CacheStorageSharedStrings* shared_strings_{};
    CacheStorageSharedArrays* shared_arrays_{};
    std::vector<bool> shared_array_indices_;
    std::size_t copied_references_{}, copied_strings_{}, copied_string_bytes_{},
        copied_compounds_{}, moved_references_{}, shared_string_references_{},
        shared_string_bytes_{};

    std::size_t inspect(Json& source, std::size_t limit, std::size_t depth) {
        if(depth>maximum_depth)throw std::runtime_error("Cache nesting is too deep");
        std::size_t height=0;
        if(source.is_object()&&source.contains(reference_key)) {
            const auto& id=source.at(reference_key);
            if(source.size()!=1||!id.is_number_unsigned())throw std::runtime_error("Invalid cache reference");
            const auto index=id.get<std::size_t>();
            if(index>=limit)throw std::runtime_error("Invalid cache reference order");
            ++uses_[index];
            if(heights_[index]==unknown_height)
                heights_[index]=inspect(values_.at(index),index,depth+1);
            height=1+heights_[index];
            reference_slots_.emplace_back(&source,index);
        } else if(source.is_array()) {
            // Scalars cannot contain references. Count their level even
            // when skipping the recursive call, including at the depth limit.
            auto& items=source.get_ref<Json::array_t&>();
            if(!items.empty())height=1;
            for(auto& child:items)
                if(child.is_structured())
                    height=std::max(height,1+inspect(child,limit,depth+1));
        } else if(source.is_object()) {
            for(auto& child:source)
                height=std::max(height,1+inspect(child,limit,depth+1));
        }
        if(height>maximum_depth-depth)throw std::runtime_error("Cache nesting is too deep");
        return height;
    }

    void consume(Json& source,std::size_t index) {
        if (shared_arrays_ && shared_array_indices_[index]) {
            auto& retained = shared_arrays_->at(index);
            if (!retained) retained = std::make_shared<const Json>(std::move(values_.at(index)));
            return;
        }
        if(shared_strings_&&index<shared_strings_->size()&&
                (*shared_strings_)[index]) {
            if(profile_) {
                ++shared_string_references_;
                shared_string_bytes_+=(*shared_strings_)[index]->size();
            }
            return;
        }
        auto& value=values_.at(index);
        // The block's descendants are complete. Retain it while another slot
        // needs it, then transfer its allocations to its final consumer.
        if(--uses_[index]==0) {
            if(profile_)++moved_references_;
            source=std::move(value);
        } else {
            if(profile_) {
                ++copied_references_;
                if(value.is_string()) {
                    ++copied_strings_;
                    copied_string_bytes_+=value.get_ref<const Json::string_t&>().size();
                } else if(value.is_structured())++copied_compounds_;
            }
            source=value;
        }
    }
};
}

#include "cache_exact_surface_sources.inc"

struct CacheStorageSources::Impl {
    std::mutex mutex;
    std::unordered_map<const void*,std::size_t> indices;
    struct Entry {
        std::shared_ptr<const void> identity;
        std::function<Json()> serialize;
    };
    std::vector<Entry> entries;
    struct SurfaceEntry {
        std::shared_ptr<const kernel::ExactSurfaceGeometry> surface;
        std::size_t index;
    };
    std::unordered_map<std::uint64_t,std::vector<SurfaceEntry>> surfaces;
    // Address keys for equal aliases also retain ownership until packing ends.
    std::vector<std::shared_ptr<const kernel::ExactSurfaceGeometry>> surface_aliases;
};

CacheStorageSources::CacheStorageSources() : impl_(std::make_unique<Impl>()) {}
CacheStorageSources::~CacheStorageSources() = default;

Json CacheStorageSources::add(std::shared_ptr<const void> identity,
        std::function<Json()> serialize) {
    if (!identity || !serialize) throw std::runtime_error("Invalid cache reference");
    std::lock_guard lock(impl_->mutex);
    const auto [entry, inserted] = impl_->indices.try_emplace(identity.get(), impl_->entries.size());
    if (inserted) impl_->entries.push_back({std::move(identity),std::move(serialize)});
    return source_token(entry->second);
}

Json CacheStorageSources::add_exact_surface(
        std::shared_ptr<const kernel::ExactSurfaceGeometry> surface) {
    if (!surface) throw std::runtime_error("Invalid cache reference");
    std::lock_guard lock(impl_->mutex);
    if (const auto found=impl_->indices.find(surface.get()); found!=impl_->indices.end())
        return source_token(found->second);
    auto& candidates=impl_->surfaces[cache_surface_hint(*surface)];
    for (const auto& candidate:candidates) if (same_cache_surface(*surface,*candidate.surface)) {
        impl_->indices.emplace(surface.get(),candidate.index);
        impl_->surface_aliases.push_back(std::move(surface));
        return source_token(candidate.index);
    }
    const auto index=impl_->entries.size();
    impl_->indices.emplace(surface.get(),index);
    impl_->entries.push_back({surface,[surface] { return kernel::exact_surface_json(*surface); }});
    // Hints only bound candidate work. Complete bit equality above is required.
    if (candidates.size()<4) candidates.push_back({std::move(surface),index});
    return source_token(index);
}

std::size_t CacheStorageSources::size() const { return impl_->entries.size(); }
Json CacheStorageSources::serialize(std::size_t index) const {
    return impl_->entries.at(index).serialize();
}

nlohmann::json pack_cache_storage(const nlohmann::json& value) {
    Writer writer;
    auto root = writer.encode(value);
    Json storage=Json::object();
    storage["format"]="zima-shared-cache-v1";
    storage["root"]=std::move(root);
    storage["values"]=std::move(writer.values);
    return compress_cache_storage(std::move(storage));
}

nlohmann::json pack_cache_storage(nlohmann::json&& value) {
    return pack_cache_storage(std::move(value),nullptr);
}

nlohmann::json pack_cache_storage(nlohmann::json&& value,
        const CacheStorageSources* sources) {
    const bool profile=std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")!=nullptr;
    const auto started=profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    Writer writer(sources);
    auto root=writer.encode(std::move(value));
    const auto encoded=profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    Json storage=Json::object();
    storage["format"]="zima-shared-cache-v1";
    storage["root"]=std::move(root);
    storage["values"]=std::move(writer.values);
    auto compressed = compress_cache_storage(std::move(storage));
    if (profile) {
        const auto finished = std::chrono::steady_clock::now();
        const auto milliseconds = [](auto from, auto to) {
            return std::chrono::duration<double, std::milli>(to - from).count();
        };
        std::fprintf(stderr,
            "Native IO cache writer encode: %.3f ms; compression: %.3f ms; strings=%zu/%.3f ms; blocks=%zu fingerprint=%.3f ms; equality=%zu/%.3f ms; bodies=%zu/%zu/%.3f ms; deferred=%zu reused=%zu equivalent=%zu\n",
            milliseconds(started, encoded), milliseconds(encoded, finished),
            writer.timings.large_strings,writer.timings.string_lookup_ms,
            writer.timings.compound_blocks,writer.timings.fingerprint_ms,writer.timings.equality_checks,
            writer.timings.equality_ms,writer.timings.body_hits,writer.timings.body_checks,
            writer.timings.body_comparison_ms,writer.timings.deferred_conversions,
            writer.timings.deferred_hits,writer.timings.equivalent_sources);
    }
    return compressed;
}

nlohmann::json unpack_cache_storage(const nlohmann::json& storage) {
    auto owned=storage;
    return unpack_cache_storage(std::move(owned));
}

nlohmann::json unpack_cache_storage(nlohmann::json&& storage) {
    return unpack_cache_storage(std::move(storage),nullptr);
}

nlohmann::json unpack_cache_storage(
        nlohmann::json&& storage, CacheStorageSharedStrings* shared_strings,
        CacheStorageSharedArrays* shared_arrays) {
    const bool profile=std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")!=nullptr;
    const auto started=profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    storage=decompress_cache_storage(std::move(storage));
    const auto decompressed=profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    if (!storage.is_object() || storage.value("format", "") != "zima-shared-cache-v1" ||
        !storage.contains("values") || !storage.at("values").is_array())
        throw std::runtime_error("Unsupported shared cache format");
    Reader reader(storage.at("values"),shared_strings,shared_arrays);
    auto result=reader.read(storage.at("root"));
    if(profile)
        std::fprintf(stderr,"Native IO cache reader decompression: %.3f ms; expansion: %.3f ms\n",
            std::chrono::duration<double,std::milli>(decompressed-started).count(),
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-decompressed).count());
    return result;
}

const nlohmann::json& resolve_cache_array(const nlohmann::json& value,
        const CacheStorageSharedArrays* shared_arrays) {
    if (!value.is_object() || !value.contains(reference_key)) return value;
    if (!shared_arrays || value.size() != 1 ||
            !value.at(reference_key).is_number_unsigned())
        throw std::runtime_error("Invalid cache reference");
    const auto index = value.at(reference_key).get<std::size_t>();
    if (index >= shared_arrays->size() || !shared_arrays->at(index) ||
            !shared_arrays->at(index)->is_array())
        throw std::runtime_error("Invalid cache reference");
    return *shared_arrays->at(index);
}

bool same_cache_value(const nlohmann::json& left, const nlohmann::json& right) {
    return exact_json_text_equal(left, right);
}
}
