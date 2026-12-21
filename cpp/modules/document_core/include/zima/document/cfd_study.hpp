#pragma once
#include <map>
#include <string>
#include <vector>

namespace zima::document {
// Definitions only. A solved field is never authoritative geometry.
struct CfdStudy {
    std::string id, name, kind, source;
    std::map<std::string,std::string> settings;
    bool operator==(const CfdStudy&) const = default;
};
}
