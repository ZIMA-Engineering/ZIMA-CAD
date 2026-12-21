#pragma once
#include <zima/mechanisms/load_history.hpp>
#include <QStringList>
#include <cmath>

namespace zima::app {
inline std::optional<analysis::LoadHistory> parse_load_history(const QString& text, analysis::LoadAxis axis,
                                                  analysis::LoadQuantity quantity, bool repeat) {
    std::vector<analysis::LoadKnot> knots;
    for (const auto& pair : text.split(';')) {
        const auto fields = pair.split('=');
        if (fields.size() != 2) return {};
        bool xOk{}, yOk{};
        const auto x = fields[0].trimmed().replace(',', '.').toDouble(&xOk);
        const auto y = fields[1].trimmed().replace(',', '.').toDouble(&yOk);
        if (!xOk || !yOk || std::abs(x) > 1.e100 || std::abs(y) > 1.e100) return {};
        knots.push_back({x,y});
    }
    return analysis::LoadHistory::create(axis,quantity,std::move(knots),repeat);
}
} // namespace zima::app
