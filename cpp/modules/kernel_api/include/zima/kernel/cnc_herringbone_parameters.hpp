#pragma once
#include <cmath>
#include <numbers>
namespace zima::kernel::gearing::cnc_herringbone {
struct Parameters {
    double module{2};unsigned teeth{20};
    double pressure_degrees{20},shift{},helix_degrees{25};
    double cutter_depth{1.25},cutter_radius{.25/(1-std::sin(20*std::numbers::pi/180))};
    double tip_shortening{},thickness_reduction{};
    double transition_half_width{5},finishing_half_width{7},finishing_arc{.3};
    bool operator==(const Parameters&)const=default;
};
}
