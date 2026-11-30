#pragma once
#include <cmath>
#include <numbers>
namespace zima::document::gear_geometry {
struct Parameters {
    double module{2};
    unsigned teeth{20};
    double pressure_degrees{20};
    double shift{};
    double helix_degrees{};
    double cutter_depth{1.25}; // coefficients multiplied by normal module
    double cutter_radius{.25/(1-std::sin(20*std::numbers::pi/180))};
    double tip_shortening{};
    double thickness_reduction{}; // normal reference-circle arc length, mm
    bool operator==(const Parameters&)const=default;
};
}
