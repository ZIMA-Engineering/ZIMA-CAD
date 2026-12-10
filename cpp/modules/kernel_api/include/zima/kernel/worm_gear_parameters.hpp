#pragma once
namespace zima::kernel::gearing {
struct WormParameters {
    double module{2},diameter_quotient{10},pressure_degrees{20};
    unsigned starts{1},wheel_teeth{40};
    int hand{1};
    double cutter_depth{1.25},cutter_radius{.25},thickness_reduction{};
};
}
