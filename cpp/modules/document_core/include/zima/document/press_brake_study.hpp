#pragma once
#include <string>
#include <vector>

namespace zima::document {
// Definitions only. A sequence is never persistent evidence of clearance.
struct BrakeTool {
    std::string id, source, variant;
    double start_mm{},length_mm{};
    bool reverse{};
    bool operator==(const BrakeTool&)const=default;
};
struct BrakeStation {
    std::string id;
    std::vector<BrakeTool> punches,dies;
    double support_span_mm{},shoulder_mm{},nose_mm{},lift_mm{};
    bool operator==(const BrakeStation&)const=default;
};
struct BrakeStep {
    std::string bend_id,station_id;
    bool reverse{},locked{};
    bool operator==(const BrakeStep&)const=default;
};
struct BrakeStudy {
    std::string id,name,body_id;
    std::string machine; // empty selects a tooling-only study
    double clearance_mm{};
    std::vector<BrakeStation> stations;
    std::vector<BrakeStep> order;
    bool operator==(const BrakeStudy&)const=default;
};
}
