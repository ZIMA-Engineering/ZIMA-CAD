#pragma once
#include "fem_linear_statics.hpp"
#include <zima/document/section.hpp>
#include <memory>
#include <functional>
#include <optional>

namespace zima::flow { struct AirfoilResult; }
namespace zima::app {
struct AirfoilLoadSettings {
    double speed{},angle{};
    std::string profile_id;
    bool manual_air{};
    double altitude_m{},temperature_C{15.},pressure_kPa{101.325};
};
struct AirfoilMeshLoad : AirfoilLoadSettings {
    std::vector<kernel::Vec3> forces_N;
    kernel::Vec3 force_N{},moment_Nm{};
    double span_mm{};
};

// Immutable target owned by the active document window. A dialog only
// stages a load, the owner publishes it on accepted confirmation.
struct AirfoilMeshTarget {
    std::string source_id,name;
    std::shared_ptr<const FemVolumeMesh> mesh;
    bool from_fem{};
    std::function<bool()> current;
    std::optional<AirfoilLoadSettings> previous;
    std::optional<AirfoilMeshLoad> pending;
};

[[nodiscard]] AirfoilMeshLoad map_airfoil_pressure(const FemVolumeMesh&,
    const document::SectionFrame& leading_edge_frame,const flow::AirfoilResult&,
    double density,double speed);
}
