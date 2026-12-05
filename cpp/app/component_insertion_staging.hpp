#pragma once
#include <zima/kernel/dimension_layout.hpp>
#include <functional>
#include <numeric>
#include <optional>

namespace zima::app {
// Presentation-only initial position, before the ordinary placement editor.
// These bounds choose free screen space; they never define a CAD reference.
inline std::optional<kernel::Vec3> component_staging_translation(
        const kernel::ModelEnvelope& existing, const kernel::ModelEnvelope& source,
        const std::array<kernel::Vec3,3>& camera_axes, double minimum_gap,
        const std::function<kernel::Vec3(kernel::Vec3)>& to_scene,
        const std::function<kernel::Vec3(kernel::Vec3)>& from_scene) {
    if(!existing.valid||!source.valid)return {};
    kernel::ModelEnvelope occupied,inserted;
    occupied.axes=inserted.axes=camera_axes;
    for(const auto point:existing.corners())occupied.include(point);
    for(const auto point:source.corners())inserted.include(to_scene(point));
    const auto middle=[](const auto& bounds) {
        return kernel::Vec3{std::midpoint(bounds.minimum.x,bounds.maximum.x),
            std::midpoint(bounds.minimum.y,bounds.maximum.y),
            std::midpoint(bounds.minimum.z,bounds.maximum.z)};
    };
    const auto center=middle(occupied),source_center=middle(inserted);
    const double gap=std::max(minimum_gap,.05*std::max({
        occupied.maximum.x-occupied.minimum.x,occupied.maximum.y-occupied.minimum.y,
        inserted.maximum.x-inserted.minimum.x,inserted.maximum.y-inserted.minimum.y}));
    // Keep the new component to the left of the scene, away from the
    // Properties window normally shown on the right. Align its center/depth.
    const kernel::Vec3 delta{occupied.minimum.x-gap-inserted.maximum.x,
        center.y-source_center.y,center.z-source_center.z};
    const auto shift=occupied.world(delta),origin=to_scene({});
    const auto result=from_scene({origin.x+shift.x,origin.y+shift.y,origin.z+shift.z});
    if(!std::isfinite(result.x)||!std::isfinite(result.y)||!std::isfinite(result.z))return {};
    return result;
}
}
