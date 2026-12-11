#pragma once
namespace zima::kernel::gearing {
struct HypoidParameters {
    double module{2.96179995294723};
    unsigned pinion_teeth{5},wheel_teeth{96};
    double offset{90},cutter_radius{95.25},pinion_spiral_degrees{65};
    double pressure_degrees{20},working_depth_factor{1.75};
    double wheel_addendum_factor{.5},clearance_factor{.125};
    double cutter_point_width{2.1},cutter_corner_factor{.38};
    bool spiral_bevel{}; // Explicit zero-offset family.
    bool operator==(const HypoidParameters&)const=default;
};
}
