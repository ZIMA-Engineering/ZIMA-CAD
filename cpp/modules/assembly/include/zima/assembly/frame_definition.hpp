#pragma once
#include <array>
#include <string>
#include <vector>
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::assembly {
// Local IDs address a Sketch entity and a particular occurrence. No row
// ordinal or position in the file system participates in source identity.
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
    bool operator==(const FramePosition&) const = default;
};
struct FrameGap {
    std::vector<std::string> supports;
    double distance{};
    bool operator==(const FrameGap&) const = default;
};
struct FrameDefinition {
    std::string id;
    std::vector<std::string> sketches;
    std::vector<FramePosition> positions;
    std::vector<FrameGap> gaps;
    bool operator==(const FrameDefinition&) const = default;
};
} // namespace zima::assembly
