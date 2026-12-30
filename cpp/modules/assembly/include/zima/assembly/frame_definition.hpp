#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::assembly {
// Local IDs address a Sketch entity and a particular occurrence. No row
// ordinal or position in the file system participates in source identity.
struct FrameArc {
    kernel::Vec3 center{},normal{};
    double sweep{}; // Signed radians. Zero denotes the original straight member.
    bool operator==(const FrameArc&) const = default;
};
struct FramePosition {
    std::string sketch,segment,first_point,last_point;
    std::string occurrence,master;
    std::string section;
    double width{},height{};
    std::array<double,2> corrections{};
    bool quarter_turn{};
    kernel::Vec3 first,last;
    std::string source_stamp;
    std::array<double,2> reach{}, slope{};
    double height_offset_mm{}; // Signed along the authored sketch normal.
    FrameArc arc{};
    double roll_degrees{}; // Non-cardinal roll when quarter_turn is false.
    std::array<std::optional<double>,2> profile_gap_mm{}; // Present for a section cope.
    int copy_orientation{}; // Zero selects legacy matching. 1 + end and width reversal bits for placed copies.
    bool operator==(const FramePosition&) const = default;
};
struct FrameGap {
    std::vector<std::string> supports;
    double distance{};
    bool operator==(const FrameGap&) const = default;
};
// A route preserves the authored runs independently of the manufactured
// positions. A run's occurrence is its stable design key, never a row number.
struct RouteElbow {
    // Same stable run/endpoint keys as Frame gaps. Port A stays on ends[0].
    std::array<std::string,2> ends;
    std::string occurrence;
    bool operator==(const RouteElbow&) const = default;
};
struct RouteFlangeSet {
    // Layer order follows the named end, even if the run is reversed.
    std::string run, endpoint;
    std::array<std::string,3> occurrences; // near flange, gasket, far flange
    double station_mm{}, installed_mm{2.}, roll_degrees{};
    std::array<double,2> insertion_mm{};
    int drilling{}; // Explicit hole count when the catalogue has alternatives.
    bool operator==(const RouteFlangeSet&) const = default;
};
// The station locates the centre between two named ports of an existing
// occurrence. Its distance follows the selected endpoint through reversal.
struct RouteStation {
    std::string run,endpoint,occurrence,near_port,far_port;
    double station_mm{},roll_degrees{};
    bool operator==(const RouteStation&) const = default;
};
struct RouteDefinition {
    std::vector<FramePosition> runs;
    std::vector<std::string> included;
    std::optional<double> minimum_mm,maximum_mm; // Absent values inherit profile Relations.
    std::vector<RouteElbow> elbows;
    std::vector<RouteFlangeSet> flange_sets;
    bool open_tees{}; // Explicit opt-in. Older routes retain unperforated stock.
    std::vector<RouteStation> stations;
    bool operator==(const RouteDefinition&) const = default;
};
// One design row per authored entity, independent of the number of blanks.
// Its occurrence identifies the first piece. Further keys are local to it.
struct FrameDivision {
    bool equal{};
    std::vector<FramePosition> runs;
    static std::string segment(const FramePosition& run,std::size_t index) {
        return index?run.occurrence+"/piece/"+std::to_string(index):run.segment;
    }
    bool operator==(const FrameDivision&) const = default;
};
struct FrameDefinition {
    std::string id;
    std::vector<std::string> sketches;
    std::vector<FramePosition> positions;
    std::vector<FrameGap> gaps;
    bool unresolved{}; // Definition retained without a current set of calculated Parts.
    std::optional<RouteDefinition> route;
    std::optional<FrameDivision> division;
    const std::vector<FramePosition>& design_positions() const {
        return route?route->runs:division?division->runs:positions;
    }
    bool operator==(const FrameDefinition&) const = default;
};
} // namespace zima::assembly
