#pragma once

#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace zima::proe_neutral {

using Point = std::array<double, 3>;
using UV = std::array<double, 2>;

struct Error : std::runtime_error {
    Error(const char* code, std::size_t line = 0) : std::runtime_error(code), line(line) {}
    std::size_t line;
};

struct Dimension {
    std::string name;
    double value, plus, minus;
};

struct Feature {
    int id;
    std::string label;
    bool suppressed;
    std::vector<int> dimensionIndices, surfaceIds;
};

struct Surface {
    int id, orientation;
    std::optional<int> quilt;
    std::string kind;
    UV lo{}, hi{};
    Point origin{}, x{}, y{}, z{};
    double radius{};
    std::vector<std::vector<int>> loops;
};

struct Edge {
    int id;
    std::array<int, 2> surfaces, directions;
    std::string kind;
    Point a{}, b{}; // Line endpoints or arc basis vectors
    Point origin{};
    double radius{}, start{}, end{};
};

struct Unrecognized {
    std::size_t line;
    std::string parent, key;
};

struct Part {
    std::string header, writer;
    std::optional<double> accuracy;
    bool relative{};
    std::vector<Unrecognized> unrecognized;
    int revision{};
    std::optional<int> massRevision;
    std::optional<double> storedVolume;
    std::string lengthUnit;
    double inchesPerUnit{};
    std::vector<Dimension> dimensions;
    std::vector<Feature> features;
    std::vector<Surface> surfaces;
    std::vector<Edge> edges;
    std::vector<int> quilts;
};

// Internal research adapter. Unrecognized geometry is inventoried by family only.
constexpr std::size_t maxBytes = 64 * 1024 * 1024;
Part readPart(std::string_view text);

struct Member {
    int id;
    bool assembly;
    std::string name;
    Point x, y, z, origin;
};
struct Assembly {
    double mmPerUnit = 0;
    std::vector<Member> members;
};
bool isAssembly(std::string_view text);
Assembly readAssembly(std::string_view text);
void normalizeMillimetres(Part&);

} // namespace zima::proe_neutral
