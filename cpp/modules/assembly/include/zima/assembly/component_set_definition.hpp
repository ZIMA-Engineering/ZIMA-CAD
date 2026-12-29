#pragma once
#include <zima/document/relation_program.hpp>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace zima::assembly {
// Layers are ordered from the bearing plane outwards on each side. The
// occurrence carries the native source, Family member and last valid pose.
struct SetLayer {
    std::string occurrence;
    std::string contact{"A"},outside{"B"};
    bool automatic_length{};
    bool operator==(const SetLayer&) const = default;
};
struct ComponentSet {
    std::string id,name,master;
    // Bearing, axis or bore, optional clocking direction, opposite bearing.
    std::array<document::PortReference,4> supports;
    std::optional<double> grip_mm;
    std::array<std::vector<SetLayer>,2> sides;
    bool unresolved{};
    bool operator==(const ComponentSet&) const = default;
};
}
