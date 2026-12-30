#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace zima::cam::brake {

// Material coordinates of a straight, constant-width strip. s runs through
// the neutral layer, depth is measured left of the oriented mid-surface.
// Each curved band keeps its native Bend identity, independently of order.
struct Band {
    std::string id;
    double developed_mm{};
    double turn_rad{}; // signed, zero only for rigid walls
    double inside_mm{};
    bool operator==(const Band&)const=default;
};
struct Strip {
    std::string body_id;
    double gauge_mm{},width_mm{};
    std::vector<Band> bands;
    // Base followed by four (bend, wall) pairs in perimeter order.
    bool four_wall_box{};
    struct ConvertedBox {double first_mm,second_mm,extension_mm;};
    std::optional<ConvertedBox> converted;
    // At most two opposite return (bend, flat) pairs follow the four walls.
    struct Return {std::size_t parent;double span_mm;};
    std::vector<Return> returns;
    [[nodiscard]] std::size_t root_bend(std::size_t bend)const;
    [[nodiscard]] std::size_t return_bend(std::size_t root)const;
    [[nodiscard]] int forming_group(std::size_t bend)const;
    [[nodiscard]] double base_span(std::size_t bend)const;
    [[nodiscard]] double punch_span(std::size_t bend)const;
    void validate()const;
    [[nodiscard]] std::size_t index(const std::string& id)const;
    [[nodiscard]] std::vector<double> fractions(bool formed)const;
};
struct Frame {
    kernel::Vec3 origin;
    double heading{};
    [[nodiscard]] kernel::Vec3 at(double along,double depth,double axial=0)const;
};
struct Station {
    Frame start;
    double mid_length{},turn{};
    [[nodiscard]] Frame frame(double u)const;
};
// No tessellation, meshing, document mutations or kernel rebuilds.
[[nodiscard]] std::vector<Station> pose(const Strip&,const std::vector<double>& fractions);
struct Setup {
    std::string punch,die;
    double opening_mm{},shoulder_mm{},nose_mm{};
    double lift_mm{}; // clearance above sheet at open ram
    // Zero retains the original centred die cut to the bend length.
    double die_length_mm{},punch_length_mm{};
    bool operator==(const Setup&)const=default;
};
inline constexpr double prototype_width_mm=1000.;
inline constexpr auto prototype_id="prototype-1000";
struct PunchBlank {
    double length_mm;
    const char* type;
};
// Fixed piece and segmented set are alternatives. Left is at negative Z.
inline constexpr std::array<PunchBlank,11> punch_stock{{
    {508.,"fixed"},{100.,"left"},{25.,"plain"},{25.,"plain"},{30.,"plain"},
    {35.,"plain"},{40.,"plain"},{45.,"plain"},{50.,"plain"},{100.,"plain"},{100.,"right"}
}};
struct PunchLayout {
    std::vector<std::size_t> stock;
    double gap_mm{};
    std::size_t split{}; // gap before this piece
    bool operator==(const PunchLayout&)const=default;
    [[nodiscard]] double span()const;
    [[nodiscard]] bool valid()const;
    void centre_gap();
};
[[nodiscard]] PunchLayout suggest_punch(double width);
// A machine with a backgauge uses front transfer. Tool-only studies keep
// their axial exchange. All distances are derived from this trial.
struct FrontTransfer {
    double stop_x{},feed_mm{},raise_mm{},pull_mm{};
    bool operator==(const FrontTransfer&)const=default;
};
struct Withdrawal {
    double raise_mm{},tilt_rad{},pull_mm{};
    // Lift off the die and feed the box rearward during ram retraction.
    // Once the ram is clear, pull toward the operator without axial travel.
    double shift_mm{};
    static constexpr double lift_start=.25,shift_start=.5,shift_end=.75;
    bool operator==(const Withdrawal&)const=default;
};
struct Operation {
    std::string bend;
    std::size_t setup{};
    bool reversed{};
    Withdrawal withdrawal;
    FrontTransfer front;
    bool operator==(const Operation&)const=default;
};
enum class Phase { Approach, Bend, Retract, Insert, Withdraw };
struct BandAxes {
    kernel::Vec3 origin,along{1.,0.,0.},up{0.,1.,0.},axis{0.,0.,1.};
    [[nodiscard]] kernel::Vec3 map(kernel::Vec3 p)const;
};
struct Placement {
    std::vector<Station> stations;
    double punch_y{},shoulder_run{};
    bool supported{};
    // Empty for the ordinary planar route. Perpendicular wings are defined
    // in the moving base frame, including their true thickness and span.
    std::vector<BandAxes> axes;
    double travel_mm{};
    std::size_t active_bend{};
    [[nodiscard]] double width(const Strip&,std::size_t n,double u)const;
    [[nodiscard]] kernel::Vec3 point(std::size_t n,double u,double depth,double axial)const;
};
// Machine-specific geometry. Dimensions in millimetres. A common carrier
// has one X and one height, with two independently positionable Z slides.
struct BackgaugeSpec {
    double bar_width,bar_height,bar_length,end_margin,min_pitch,max_pitch;
    double beam_width,beam_depth,beam_height,park_margin,max_x;
    [[nodiscard]] double pitch(double support_width)const;
};
inline constexpr BackgaugeSpec prototype_gauge{16.,6.,76.,4.,20.,900.,prototype_width_mm,24.,20.,35.,600.};
struct GaugeBlock {kernel::Vec3 low,high;};
struct Backgauge {
    BackgaugeSpec spec;
    double x{},y{},offset_z{},park_x{};
    [[nodiscard]] std::array<GaugeBlock,3> blocks(double nose_x)const;
    // A stroke starts with the stops moving to X. They hold through
    // forming and clear the nose during the first half of ram return.
    [[nodiscard]] double position(double progress)const;
    [[nodiscard]] double position(Phase phase,double fraction)const;
};
// Two fingers on symmetric Z tracks. X is the exact rear support plane
// of the stationary blank before the ram moves.
[[nodiscard]] Backgauge locate_backgauge(const Strip&,const std::vector<double>&,
                                         const Operation&,const Setup&,const BackgaugeSpec& =prototype_gauge);
struct CyclePose {
    Phase phase;
    double fraction;
    bool positioning{};
};
[[nodiscard]] CyclePose prototype_cycle(double progress);
struct BoxSection {
    Strip route;
    std::vector<double> state;
    std::vector<std::size_t> indices;
    std::size_t root{};
    std::size_t far_bend{},near_bend{};
    double travel_mm{};
};
[[nodiscard]] BoxSection box_section(const Strip&,const std::vector<double>&,const Operation&);
// Feed is X, vertical is Y, tooling is parallel to Z. The die crown is Y=0.
// A left/right reversal rotates the entire workpiece, including its axial ends.
[[nodiscard]] Placement stroke(const Strip&,const std::vector<double>& before,
    const Operation&,const Setup&,Phase phase,double fraction);

enum class Status { Found, Optimal, Timeout, Infeasible, Unsupported };
enum class Verdict { Clear, Blocked, Unknown };
struct Witness {
    std::string first,second;
    Phase phase{};
    double fraction{},turn_rad{},punch_y{};
    kernel::Vec3 location;
};
struct Trial {
    Verdict verdict{Verdict::Unknown};
    std::optional<Witness> witness;
    Withdrawal withdrawal;
    FrontTransfer front;
};
using Check=std::function<Trial(const std::vector<double>& before,const Operation&,bool forward)>;
struct Search {
    std::vector<Setup> setups;
    std::vector<std::optional<Operation>> locked; // in manufacturing order
    std::size_t max_trials{10000};
    std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::time_point::max()};
    bool first_valid{true};
    double setup_cost{1},reverse_cost{1};
    // Opt in only with a thread-safe check on immutable inputs.
    unsigned forward_workers{1};
};
struct Obstruction {
    Operation operation;
    std::vector<double> before;
    Witness contact;
};
struct Plan {
    Status status{Status::Unsupported};
    std::vector<Operation> operations;
    std::optional<Obstruction> obstruction;
    std::size_t trials{},cache_hits{};
    double cost{};
};
// Backward feasibility is a filter. A result always requires an independent
// forward pass through all operations, including entry and withdrawal.
[[nodiscard]] Plan solve(const Strip&,const Search&,const Check&);
}
