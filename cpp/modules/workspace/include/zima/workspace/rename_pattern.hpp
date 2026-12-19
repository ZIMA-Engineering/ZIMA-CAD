#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace zima::workspace {
struct RenameField {
    enum class Mode { Text, Offset, Sequence };
    std::size_t first{}, length{}; // Half-open, measured in original Unicode code points.
    Mode mode{};
    std::u32string text;
    int number{}, step{1};
};

// Every field reads the original stem. Width changes cannot shift another
// field. A model and its companion Drawing share one zero-based ordinal.
inline std::optional<std::u32string> renamed_stem(const std::u32string& stem,
    std::vector<RenameField> fields, int ordinal) {
    if (ordinal < 0 || fields.empty()) return std::nullopt;
    std::ranges::sort(fields,{},&RenameField::first);
    std::size_t cursor=0;
    std::u32string result;
    for (const auto& field : fields) {
        if (field.first < cursor || !field.length || field.first > stem.size() ||
            field.length > stem.size()-field.first) return std::nullopt;
        result.append(stem,cursor,field.first-cursor);
        cursor=field.first+field.length;
        if (field.mode == RenameField::Mode::Text) {
            result+=field.text;
            continue;
        }
        std::int64_t value=0;
        constexpr auto limit=std::numeric_limits<std::int64_t>::max();
        for (auto i=field.first;i<cursor;++i) {
            const auto digit=stem[i]-U'0';
            if (digit>9) return std::nullopt;
            if (field.mode==RenameField::Mode::Offset) {
                if (value>(limit-digit)/10) return std::nullopt;
                value=value*10+digit;
            }
        }
        if (field.mode==RenameField::Mode::Sequence)
            value=static_cast<std::int64_t>(field.step)*ordinal;
        else if (field.number>0 && value>limit-field.number) return std::nullopt;
        value+=field.number;
        if (value<0) return std::nullopt;
        const auto digits=std::to_string(value);
        if (digits.size()>field.length) return std::nullopt;
        result.append(field.length-digits.size(),U'0');
        result.append(digits.begin(),digits.end());
    }
    result.append(stem,cursor);
    if (result.empty()) return std::nullopt;
    return result;
}
} // namespace zima::workspace
