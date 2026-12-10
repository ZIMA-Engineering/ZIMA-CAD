#pragma once
#include <zima/document/v_pulley_geometry.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/sketcher/sketch.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>

namespace zima::document {
struct HistoryContainer;
struct MechVPulleyParameters : v_pulley_geometry::Parameters {
    // Exact private authored meridian, including the last valid placed frame.
    std::string section;
    bool operator==(const MechVPulleyParameters&) const = default;
};
void validate_mech_v_pulley(const MechVPulleyParameters&);
[[nodiscard]] nlohmann::json serialize_mech_v_pulley(const MechVPulleyParameters&);
[[nodiscard]] MechVPulleyParameters load_mech_v_pulley(const nlohmann::json&);
[[nodiscard]] HistoryContainer create_mech_v_pulley();
[[nodiscard]] HistoryContainer resolve_mech_v_pulley_draft(HistoryContainer,
    const kernel::ViewerReferenceGeometry&);
[[nodiscard]] std::vector<kernel::ViewerEdge> mech_v_pulley_preview_edges(const HistoryContainer&);
// An explicit groove restricts preparation to that exact datum, independent of
// the total groove count. Omission retains the complete ordinary presentation.
[[nodiscard]] kernel::ViewerMesh v_pulley_pitch_centerlines(const HistoryContainer&,
    std::optional<unsigned> groove = {});
}
