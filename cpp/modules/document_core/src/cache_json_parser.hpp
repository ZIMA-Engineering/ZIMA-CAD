#pragma once

#include <nlohmann/json.hpp>
#include <string>

namespace zima::document::detail {
// Match json::parse(text, nullptr, false), including numeric types and errors.
nlohmann::json parse_cache_json(const std::string& text);
}
