#pragma once

#include <string>
#include <vector>

namespace zima::document {
// A group is a Tree folder, never an extra modelling step. Members retain
// their existing owners, references and relative history positions.
struct FeatureGroup {
    std::string id;
    int number{};
    std::vector<std::string> members;
    bool operator==(const FeatureGroup&) const = default;
};
}
