#pragma once
#include <zima/cam/print_playback.hpp>
#include <iosfwd>
#include <optional>
#include <stop_token>

namespace zima::cam::printing {
// Offline test rig. The machine illustration is independent of the planner.
inline constexpr Point print_volume{160.,112.,100.};
inline constexpr Point print_start{80.,56.,5.};
inline constexpr double road_width=.5, filament_diameter=1.75;
enum class Up { Z, MinusZ, X, MinusX, Y, MinusY };
// The frame origin is the bed centre. Machine XY zero is the lower left.
struct Plate {
    Point origin, rotation_degrees;
    bool operator==(const Plate&)const=default;
};
struct ModelFrame {
    Point origin,x,y,z;
    Point model(Point machine) const;
};
inline Point start_position(Point volume){return {volume.x*.5,volume.y*.5,volume.z<5.?volume.z:5.};}
[[nodiscard]] ModelFrame model_frame(const Plate&,Point volume=print_volume);
[[nodiscard]] Plate suggested_plate(const kernel::BodyResult&);
struct Settings {
    Up up{Up::Z};
    double height{.25};
    int fill_percent{20};
    bool supports{true};
    std::optional<Plate> plate;
    int feed_percent{100};
    // Empty for a rigid group. Otherwise one XY centre per source on the plate.
    std::vector<Point> centres;
    double minimum_gap{};
    Point volume{print_volume};
    bool operator==(const Settings&)const=default;
};
enum class Issue { Geometry, Envelope, Section, TooThin, Limit, Cancelled, Unsupported, Clearance };
struct Failure : std::runtime_error {
    Issue issue;
    explicit Failure(Issue code):std::runtime_error("3D print calculation failed"),issue(code){}
};
struct Job {
    Settings settings;
    Point size;
    std::size_t layer_count;
    Timeline timeline;
    bool unresolved_support{};
};
using Inputs=std::vector<kernel::BodySnapshot>;
[[nodiscard]] Plate suggested_plate(const Inputs& bodies);
[[nodiscard]] std::vector<Point> arrange(const Inputs& bodies,const Plate&,double gap,Point volume=print_volume);
[[nodiscard]] std::vector<Point> body_offsets(const Inputs& bodies,const Settings&);
[[nodiscard]] Job slice_bodies(const Inputs&,Settings = {},std::stop_token = {});
[[nodiscard]] Job slice_body(const kernel::BodyResult&,Settings = {},std::stop_token = {});
void write_gcode(const Job&, std::ostream&);
} // namespace zima::cam::printing
