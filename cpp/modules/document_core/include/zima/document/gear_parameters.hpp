#pragma once
#include <cmath>
#include <numbers>
namespace zima::document::gear_geometry {
enum class Kind { External, Internal, Bevel, Worm, WormWheel };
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
    Kind kind{Kind::External};
    unsigned pinion_cutter_teeth{30};
    double pinion_cutter_shift{};
    double rim_thickness{6};
    unsigned mating_teeth{40};
    double shaft_angle_degrees{90};
    double worm_diameter_quotient{10};
    unsigned worm_starts{1};
    int worm_hand{1};
    bool operator==(const Parameters&)const=default;
};
}
