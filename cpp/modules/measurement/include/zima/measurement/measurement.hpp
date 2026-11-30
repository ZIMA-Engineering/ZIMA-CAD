#pragma once
#include <zima/kernel/measurement.hpp>

namespace zima::measurement {
struct MeasurementGeometry {
    zima::kernel::MeasurementReference reference;
    zima::kernel::MeasurementValues values;
    // Derived from the persisted exact circle or cylindrical surface; inspection-only.
    std::optional<double> diameter;
    std::vector<zima::kernel::Vec3> points;
    std::vector<std::array<zima::kernel::Vec3,2>> segments;
    std::vector<std::array<zima::kernel::Vec3,3>> triangles;
    std::optional<std::pair<zima::kernel::Vec3,zima::kernel::Vec3>> axis, plane;
    bool approximate{}, solid{};
    std::vector<kernel::FaceReference> source_faces;
};
[[nodiscard]] std::optional<MeasurementGeometry> measure_entity(
    const zima::kernel::ViewerMesh&, const zima::kernel::MeasurementReference&);
[[nodiscard]] std::optional<zima::kernel::MeasurementDistance> measure_distance(
    const MeasurementGeometry&, const MeasurementGeometry&);
// Returns the smaller exact angle between two planar entities in degrees.
// Parallel and antiparallel planes deliberately return no angle so the
// measurement inspector can report their meaningful shortest distance.
[[nodiscard]] std::optional<zima::kernel::MeasurementValue> measure_plane_angle(
    const MeasurementGeometry&, const MeasurementGeometry&);
} // namespace zima::measurement
