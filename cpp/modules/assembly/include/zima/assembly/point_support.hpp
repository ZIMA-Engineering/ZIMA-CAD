#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <functional>

namespace zima::assembly {
// All values are in construction world coordinates. The projector is bound
// to one immutable native support and never looks up geometry during motion.
struct PointSupport {
    kernel::Vec3 point,origin,direction;
    bool planar{},inverse{};
    std::function<kernel::Vec3(kernel::Vec3)> project;
    std::optional<double> segment_length;
    std::function<double(kernel::Vec3,kernel::Vec3)> travel;
    [[nodiscard]] kernel::Vec3 error(kernel::Vec3 p,bool bounded=true) const;
};
[[nodiscard]] std::optional<PointSupport> resolve_point_support(
    const AssemblyDocument&,const ComponentPlacementReference&);
}
