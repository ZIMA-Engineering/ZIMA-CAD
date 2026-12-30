#pragma once
#include <zima/kernel/measurement.hpp>
#include <optional>
#include <string>
#include <vector>

namespace zima::document {
// Canonical lengths in mm and angles in degrees. Stable model references,
// never labels, identify the same physical variable within an occurrence.
struct ToleranceTerm {
    std::string name, source{"manual"}, path, owner, key;
    double factor{1.}, nominal{};
    std::optional<double> lower, upper, mean, sigma;
    bool uniform{};
    std::vector<kernel::MeasurementReference> supports;
    bool operator==(const ToleranceTerm&) const = default;
};
struct ToleranceStudy {
    std::string id, name;
    bool suppressed{};
    std::vector<kernel::MeasurementReference> references;
    std::optional<kernel::Vec3> direction;
    std::vector<ToleranceTerm> terms;
    std::optional<double> required_min, required_max;
    bool operator==(const ToleranceStudy&) const = default;
};
struct ManufacturingTolerance {
    std::string grade; // Empty, ISO 2768-1:1989 class, or named custom rule.
    struct Range {
        std::string kind;
        double from{}, through{}, deviation{};
        bool operator==(const Range&) const = default;
    };
    std::vector<Range> ranges;
    bool operator==(const ManufacturingTolerance&) const = default;
};
std::string store_tolerances(const std::vector<ToleranceStudy>& studies,
                             const ManufacturingTolerance* manufacturing);
void load_tolerances(const std::string& data, std::vector<ToleranceStudy>& studies,
                     ManufacturingTolerance* manufacturing);
}
