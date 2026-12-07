#pragma once
#include <zima/sketcher/sketch.hpp>
#include <memory>

namespace zima::document::helical_geometry {
// Operation-local preparation of one exact, closed native Sketch contour.
// No display samples, document mutations or persistent caches participate.
class BaseContour {
public:
    explicit BaseContour(const sketcher::Sketch& sketch);
    [[nodiscard]] kernel::Vec3 center() const;
    [[nodiscard]] double length() const;
    [[nodiscard]] double station(kernel::Vec3 point) const;
    [[nodiscard]] std::pair<kernel::Vec3,kernel::Vec3> at(double station) const;
    [[nodiscard]] const std::vector<double>& boundaries() const;
private:
    struct Data;
    std::shared_ptr<const Data> data_;
};
}
