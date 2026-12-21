#pragma once
#include <zima/assembly/pitch_transmission_geometry.hpp>
namespace zima::assembly {
void capture_gear_source(PartOccurrence&,const document::PartDocument&);
[[nodiscard]] bool is_tooth_flank_key(std::string_view);
struct ToothFlank {
    document::NativePitchCircle gear;
    unsigned copy{};
    bool right{},positive_width{};
};
enum class ToothFitIssue { None, InvalidPair, OppositeFlanks, DifferentWidths, OutsideContact };
struct ToothFit {
    PitchTransmissionGeometry pitch;
    ToothFitIssue issue{ToothFitIssue::InvalidPair};
    double turn_degrees{};
    kernel::Vec3 start,end;
};
// The first wheel stays fixed. Angles are about the second wheel's own +Z.
// Endpoints are on the nominal transverse involutes in the owning Assembly.
[[nodiscard]] ToothFit align_tooth_flanks(const ToothFlank&,const ToothFlank&);
[[nodiscard]] std::optional<ToothFlank> resolve_tooth_flank(const AssemblyDocument&,
    const document::PartDocument&,const kernel::FaceReference&);
[[nodiscard]] std::optional<ToothFlank> resolve_tooth_flank(const AssemblyDocument&,const MateReference&);
[[nodiscard]] const char* tooth_fit_error(const ToothFit&);
[[nodiscard]] ComponentPlacement rotate_gear(const ComponentPlacement&,
    const document::NativePitchCircle&,double degrees);
}
