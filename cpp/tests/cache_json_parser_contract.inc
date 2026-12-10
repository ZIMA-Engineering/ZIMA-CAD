#include "../modules/document_core/src/cache_json_parser.hpp"
#include <bit>
#include <cfenv>
#include <future>
#include <random>

namespace cache_json_contract {
bool exact(const json& a, const json& b) {
    if (a.type() != b.type()) return false;
    if (a.is_number_float())
        return std::bit_cast<std::uint64_t>(a.get<double>()) ==
               std::bit_cast<std::uint64_t>(b.get<double>());
    if (a.is_array()) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (!exact(a[i], b[i])) return false;
        return true;
    }
    if (a.is_object()) {
        if (a.size() != b.size()) return false;
        for (auto it = a.begin(); it != a.end(); ++it) {
            const auto other = b.find(it.key());
            if (other == b.end() || !exact(it.value(), *other)) return false;
        }
        return true;
    }
    return a.is_discarded() || a == b;
}

void check(const std::string& text) {
    const auto expected = json::parse(text, nullptr, false);
    const auto actual = zima::document::detail::parse_cache_json(text);
    require(exact(expected, actual), "Cache JSON parsing changed exact typed values or acceptance");
}

void verify() {
    const std::vector<std::string> cases = {
        R"([null,true,false,0,-0,1,-1,1.0,-0.0,1e0,1e-300,5e-324])",
        R"([9223372036854775807,9223372036854775808,18446744073709551615,18446744073709551616,-9223372036854775809])",
        R"({"name":"\u010d\u0430\ud83d\ude00","nul":"a\u0000b","a\u0000b":123,"x":1,"x":2})",
        R"(["escaped \\\" -0 text", -0, "-0 \\\\", "abc -0 \\", -0.0])",
        R"([1.7976931348623157e308,2.2250738585072014e-308,-1e-999,1e-999,1.234567890123456789])",
        "\xef\xbb\xbf{\"bom\":true}",
        "", "[", "[1,]", "{a:1}", "NaN", "Infinity", "01", "-01", "1.",
        ".1", "1e", "true false", "[1e999]", "[1e309]", "\"\\ud800\"",
        "\"\\udc00\"", "\"\\x10\"", std::string("\"a\0b\"", 5), "\"\xc0\xaf\"",
        std::string(2000, '9'), "-" + std::string(2000, '9')};
    for (const auto& text : cases) check(text);

    std::mt19937_64 random(0x5a494d41);
    auto numbers = json::array();
    for (std::size_t i = 0; i < 100000; ++i) {
        const auto value = std::bit_cast<double>(random());
        if (std::isfinite(value)) numbers.push_back(value);
    }
    check(numbers.dump());

    std::string decimals = "[";
    for (std::size_t i = 0; i < 100000; ++i) {
        if (i) decimals += ',';
        if (random() % 2) decimals += '-';
        decimals += "0.";
        const auto digits = 1 + random() % 80;
        for (std::size_t digit = 0; digit < digits; ++digit)
            decimals += char('0' + random() % 10);
        decimals += 'e';
        decimals += std::to_string(int(random() % 601) - 300);
    }
    decimals += ']';
    check(decimals);

    for (std::size_t sample = 0; sample < 10000; ++sample) {
        std::string text(random() % 128, '\0');
        for (auto& ch : text) ch = static_cast<char>(random() % 256);
        check(text);
    }

    // The optimized DOM has its own depth limit; it must not narrow the
    // existing parser contract. Check deep values without recursive comparison.
    for (std::size_t depth : {256u, 1024u, 1100u}) {
        const auto text = std::string(depth, '[') + "0" + std::string(depth, ']');
        auto actual = zima::document::detail::parse_cache_json(text);
        const json* value = &actual;
        for (std::size_t i = 0; i < depth; ++i) {
            require(value->is_array() && value->size() == 1, "Cache parser narrowed nesting acceptance");
            value = &value->front();
        }
        require(value->is_number_unsigned() && value->get<std::uint64_t>() == 0,
            "Deep cache value changed");
    }

    struct RestoreRounding {
        int mode = std::fegetround();
        ~RestoreRounding() { std::fesetround(mode); }
    } restore;
    for (int mode : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        require(std::fesetround(mode) == 0, "Cannot configure rounding test");
        check(R"([0.1,-0.1,1.234567890123456789,5e-324,1.0000000000000001,2.2250738585072014e-308])");
        check(cases.front());
    }
    std::fesetround(restore.mode);

    std::vector<std::future<void>> readers;
    for (int worker = 0; worker < 4; ++worker)
        readers.push_back(std::async(std::launch::async, [&cases] {
            for (int repeat = 0; repeat < 20; ++repeat)
                for (const auto& text : cases) check(text);
        }));
    for (auto& reader : readers) reader.get();
    std::cout << "Cache JSON parser: exact values, numeric limits, UTF-8, malformed inputs, depth, rounding and parallel readers passed\n";
}
}
