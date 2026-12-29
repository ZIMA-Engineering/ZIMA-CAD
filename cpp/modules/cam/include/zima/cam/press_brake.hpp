#pragma once
#include <zima/kernel/geometry_kernel.hpp>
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
    bool operator==(const Setup&)const=default;
};
struct Operation {
    std::string bend;
    std::size_t setup{};
    bool reversed{};
    bool operator==(const Operation&)const=default;
};
enum class Phase { Approach, Bend, Retract, Insert, Withdraw };
struct Placement {
    std::vector<Station> stations;
    double punch_y{},shoulder_run{};
    bool supported{};
};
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
};
using Check=std::function<Trial(const std::vector<double>& before,const Operation&,bool forward)>;
struct Search {
    std::vector<Setup> setups;
    std::vector<std::optional<Operation>> locked; // in manufacturing order
    std::size_t max_trials{10000};
    std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::time_point::max()};
    bool first_valid{true};
    double setup_cost{1},reverse_cost{1};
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
