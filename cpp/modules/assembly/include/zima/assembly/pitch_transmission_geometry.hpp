#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/native_pitch_circle.hpp>
#include <zima/document/gear_pair_pitch.hpp>

namespace zima::assembly {
enum class PitchTransmissionIssue {
    None, InvalidGeometry, UnsupportedPair, NonparallelAxes, NoAxialOverlap,
    NoncoplanarGrooves, ProfileMismatch, InvalidSpacing, GearPitch,
    NegativeBacklash, RootTipInterference, NoToothContact
};
struct PitchTransmissionGeometry {
    PitchTransmissionIssue issue{PitchTransmissionIssue::InvalidGeometry};
    document::gear_geometry::PairPitchIssue gear_issue{document::gear_geometry::PairPitchIssue::None};
    double center_distance{},axial_overlap{},same_axis_rate_ratio{};
    double first_working_radius{},second_working_radius{},transverse_backlash{};
    double transverse_contact_ratio{},overlap_contact_ratio{};
};
// Joint coordinates are relative to their parent. A wheel fixed to the
// parent instead of the child reverses its speed in the carrier frame.
struct GearJointPair {
    std::string first,second;
    bool reverse_relative_rate{};
};
[[nodiscard]] std::optional<GearJointPair> match_gear_joints(
    const AssemblyDocument&,const PlanarMechanismDefinition&,const MechanismPitchTransmission&,
    const std::array<document::NativePitchCircle,2>&);

// Current authored native circles already placed in the SAME owning Assembly.
// Checks nominal geometry and retained analytic flank intervals, not authored
// tooth phase, collision over a cycle, belt tension/slip or material strength.
// Bearing ownership, direction and common rigid carrier are checked separately.
[[nodiscard]] PitchTransmissionGeometry inspect_pitch_transmission(
    MechanismPitchTransmissionKind,const document::NativePitchCircle&,
    const document::NativePitchCircle&,double linear_tolerance=1e-8,double angular_tolerance=1e-10);
}
