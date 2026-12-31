#pragma once
#include <zima/document/placement_types.hpp>
#include <optional>
#include <vector>

namespace zima::document {
struct PrintSimulation {
    std::string id,name;
    std::string printer{"zc-print-01"};
    double height{.25};
    int fill_percent{20},feed_percent{100};
    bool operator==(const PrintSimulation&)const=default;
};
// A Part-owned manufacturing definition. Only authored inputs persist.
// A missing Body ID remains available for explicit repair.
struct PrintStudy {
    std::string id,name,body_id;
    std::optional<Placement> plate;
    std::string filament{"PLA"};
    std::string color{"#1CD6CC"};
    bool supports{};
    std::vector<PrintSimulation> simulations;
    bool operator==(const PrintStudy&)const=default;
};
} // namespace zima::document
