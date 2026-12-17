#include "cache_json_parser.hpp"
#include <simdjson.h>
#include <cfenv>
#include <cstdint>

namespace zima::document::detail {
namespace {
using Json = nlohmann::json;

bool has_signed_integer_zero(const std::string& text) {
    auto negative = text.find("-0");
    auto quote = text.find('"');
    while (negative != std::string::npos) {
        if (quote != std::string::npos && quote < negative) {
            auto end = text.find('"', quote + 1);
            while (end != std::string::npos) {
                auto escaped = end;
                while (escaped > quote && text[escaped - 1] == '\\') --escaped;
                if ((end - escaped) % 2 == 0) break;
                end = text.find('"', end + 1);
            }
            if (end == std::string::npos) break; // Let the parser reject it.
            if (negative < end) negative = text.find("-0", end + 1);
            quote = text.find('"', end + 1);
        } else {
            const auto next = negative + 2;
            if (next == text.size() || text[next] == ',' || text[next] == ']' ||
                text[next] == '}' || text[next] == ' ' || text[next] == '\t' ||
                text[next] == '\r' || text[next] == '\n') return true;
            negative = text.find("-0", next);
        }
    }
    return false;
}

Json materialize(simdjson::dom::element value) {
    using Type = simdjson::dom::element_type;
    switch (value.type()) {
    case Type::ARRAY: {
        auto result = Json::array();
        const auto array = value.get_array().value();
        result.get_ref<Json::array_t&>().reserve(array.size());
        for (auto item : array) result.push_back(materialize(item));
        return result;
    }
    case Type::OBJECT: {
        auto result = Json::object();
        const auto object = value.get_object().value();
        for (auto item : object)
            result[std::string(item.key)] = materialize(item.value);
        return result;
    }
    case Type::INT64: {
        const auto number = value.get_int64().value();
        // The existing parser stores nonnegative integer literals as unsigned.
        return number < 0 ? Json(number) : Json(static_cast<std::uint64_t>(number));
    }
    case Type::UINT64: return Json(value.get_uint64().value());
    case Type::DOUBLE: return Json(value.get_double().value());
    case Type::STRING: return Json(std::string(value.get_string().value()));
    case Type::BOOL: return Json(value.get_bool().value());
    case Type::NULL_VALUE: return Json(nullptr);
    case Type::BIGINT: return Json::parse(std::string(value.get_bigint().value()));
    }
    throw simdjson::simdjson_error(simdjson::INCORRECT_TYPE);
}
}

nlohmann::json parse_cache_json(const std::string& text) {
    // Keep the established numeric contract for nonstandard rounding and -0.
    // Quoted BRep archives may contain '-0'; their text must not disable the
    // fast path. All DOM strings and arrays are copied before the parser dies.
    if (std::fegetround() != FE_TONEAREST || has_signed_integer_zero(text))
        return Json::parse(text, nullptr, false);

    simdjson::dom::parser parser;
    simdjson::dom::element root;
    if (parser.parse(text).get(root)) return Json::parse(text, nullptr, false);
    try {
        return materialize(root);
    } catch (const nlohmann::json::exception&) {
        // Preserve the existing parser's range acceptance and discarded state.
        return Json::parse(text, nullptr, false);
    } catch (const simdjson::simdjson_error&) {
        return Json::parse(text, nullptr, false);
    }
}
}
