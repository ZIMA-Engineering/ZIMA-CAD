#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <algorithm>
#include <cmath>

namespace zima::document::detail {
// Visit either one mesh or its ordered packets. Preserve the flat scene's
// sample order, including its exclusion of built-in origin annotations.
template<class Visit>
double viewer_bounds_diagonal(const Visit& visit) {
    bool has_bounds = false;
    zima::kernel::Vec3 min_point{};
    zima::kernel::Vec3 max_point{};
    const auto include = [&](const zima::kernel::Vec3& point) {
        if (!has_bounds) {
            min_point = max_point = point;
            has_bounds = true;
            return;
        }
        min_point.x = std::min(min_point.x, point.x);
        min_point.y = std::min(min_point.y, point.y);
        min_point.z = std::min(min_point.z, point.z);
        max_point.x = std::max(max_point.x, point.x);
        max_point.y = std::max(max_point.y, point.y);
        max_point.z = std::max(max_point.z, point.z);
    };
    visit([](const auto& mesh, const auto& include) {
        for (const auto& vertex : mesh.vertices) include(vertex);
    },include);
    visit([](const auto& mesh, const auto& include) {
        for (const auto& edge : mesh.edges) {
            if (edge.reference.semantic_key.starts_with("origin:")) continue;
            for (const auto& point : edge.points) include(point);
        }
    },include);
    visit([](const auto& mesh, const auto& include) {
        for (const auto& point : mesh.points) {
            if (point.reference.semantic_key.starts_with("origin:")) continue;
            include(point.position);
        }
    },include);
    visit([](const auto& mesh, const auto& include) {
        for (const auto& axis : mesh.axes) {
            if (axis.reference.semantic_key.starts_with("origin:")) continue;
            include(axis.point);
            include({axis.point.x + axis.direction.x * axis.display_length,
                     axis.point.y + axis.direction.y * axis.display_length,
                     axis.point.z + axis.direction.z * axis.display_length});
        }
    },include);
    if (!has_bounds) return 0.0;
    return std::sqrt(
        (max_point.x - min_point.x) * (max_point.x - min_point.x) +
        (max_point.y - min_point.y) * (max_point.y - min_point.y) +
        (max_point.z - min_point.z) * (max_point.z - min_point.z));
}
}
