#pragma once
#include <zima/document/placement_types.hpp>
#include <optional>
#include <vector>

namespace zima::document {
struct PrintPreset {
    std::string printer{"zc-print-01"};
    double height{.25};
    int fill_percent{20},feed_percent{100};
    double width{160},depth{112},limit_z{100};
    bool operator==(const PrintPreset&)const=default;
};
struct PrintSimulation : PrintPreset {
    std::string id,name;
    bool operator==(const PrintSimulation&)const=default;
};
// A Part-owned manufacturing definition. Only authored inputs persist.
// A missing Body ID remains available for explicit repair.
struct PrintBody {
    std::string id;
    // In separate mode XY locates the footprint centre relative to the plate centre.
    double x{},y{};
    bool operator==(const PrintBody&)const=default;
};
struct PrintStudy {
    std::string id,name;
    std::vector<PrintBody> bodies;
    bool separate{};
    double minimum_gap{};
    PrintPreset defaults;
    std::optional<Placement> plate;
    std::string filament{"PLA"};
    std::string color{"#1CD6CC"};
    bool supports{};
    std::vector<PrintSimulation> simulations;
    bool operator==(const PrintStudy&)const=default;
};
} // namespace zima::document
