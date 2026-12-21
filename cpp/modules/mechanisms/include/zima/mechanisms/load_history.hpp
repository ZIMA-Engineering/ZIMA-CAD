#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace zima::analysis {

// A prescribed scalar, independent of the playback clock, display mesh and
// particular solver consuming it. Angles are signed, unwrapped joint angles.
enum class LoadAxis { Seconds, Degrees };
enum class LoadQuantity { ForceN, PressureMPa, HeatPowerW, CurrentA };
struct LoadKnot { double position, value; };

class LoadHistory {
public:
    static std::optional<LoadHistory> create(LoadAxis axis, LoadQuantity quantity,
                                             std::vector<LoadKnot> knots, bool repeat = false) {
        if (knots.empty()) return {};
        for (std::size_t i = 0; i < knots.size(); ++i) {
            const auto [x, y] = knots[i];
            if (!std::isfinite(x) || !std::isfinite(y) || (i && x <= knots[i-1].position)) return {};
        }
        const double span = knots.back().position - knots.front().position;
        if (!std::isfinite(span) || (repeat && (span <= 0 || knots.back().value != knots.front().value))) return {};
        return LoadHistory(axis, quantity, std::move(knots), repeat ? span : 0.);
    }

    [[nodiscard]] LoadAxis axis() const { return axis_; }
    [[nodiscard]] LoadQuantity quantity() const { return quantity_; }
    [[nodiscard]] double period() const { return period_; }
    [[nodiscard]] const auto& knots() const { return knots_; }

    // A missing angle is not zero. Outside a non-repeating history hold the
    // nearest endpoint. A single knot defines a constant.
    [[nodiscard]] std::optional<double> evaluate(double seconds, std::optional<double> degrees = {}) const {
        if (axis_ == LoadAxis::Degrees && !degrees) return {};
        double x = axis_ == LoadAxis::Seconds ? seconds : *degrees;
        if (!std::isfinite(x)) return {};
        const auto start = knots_.front().position;
        if (period_ && (x < start || x >= knots_.back().position)) {
            const auto offset = std::fmod(x - start, period_);
            if (!std::isfinite(offset)) return {};
            x = start + (offset < 0. ? period_ + offset : offset);
        }
        if (x <= start) return knots_.front().value;
        if (x >= knots_.back().position) return knots_.back().value;
        const auto it = std::ranges::lower_bound(knots_, x, {}, &LoadKnot::position);
        const auto& a = it[-1];
        const auto& b = *it;
        return std::lerp(a.value, b.value, (x - a.position) / (b.position - a.position));
    }
private:
    LoadHistory(LoadAxis axis, LoadQuantity quantity, std::vector<LoadKnot> knots, double period)
        : axis_(axis), quantity_(quantity), knots_(std::move(knots)), period_(period) {}
    LoadAxis axis_;
    LoadQuantity quantity_;
    std::vector<LoadKnot> knots_;
    double period_;
};
}
