#pragma once
#include <cmath>
#include <numbers>
namespace zima::document::gear_geometry {
enum class Kind { External, Internal, Bevel, Worm, WormWheel, Herringbone, InternalHelical, Rack, Hypoid, SpiralBevel, Sprocket };
[[nodiscard]] inline bool is_internal(Kind kind) {return kind==Kind::Internal||kind==Kind::InternalHelical;}
[[nodiscard]] inline bool is_face_milled(Kind kind) {return kind==Kind::Hypoid||kind==Kind::SpiralBevel;}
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
    bool herringbone_groove{};
    double herringbone_groove_width{2};
    double herringbone_groove_depth{.5}; // radial depth below the generated root
    double herringbone_transition_width{10}; // full axial width of the smooth CNC reversal
    double herringbone_relief_width{14}; // full axial width of the finishing passes
    double herringbone_flank_relief{.3}; // transverse reference-circle arc at the centre
    bool face_milled_wheel{};
    unsigned chain_size{8}; // B-series simplex roller chain, e.g. 8 = 08B-1
    double face_mill_offset{90};
    double face_mill_radius{95.25};
    double face_mill_point_width{2.1};
    double face_mill_wheel_addendum{.5};
    double face_mill_clearance{.125};
    bool operator==(const Parameters&)const=default;
};
[[nodiscard]] inline bool uses_cnc_herringbone(const Parameters& p) {
    return p.kind==Kind::Herringbone&&!p.herringbone_groove;
}
}
