#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/document/v_pulley_geometry.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <optional>
#include <variant>

namespace zima::document {
class PartDocument;
enum class NativePitchIssue { None, MissingReference, InactiveOwner, UnresolvedOwner, UnsupportedOwner, InvalidGeometry };
struct NativePitchCircle {
    std::string owner_id,semantic_key,body_id;
    kernel::Vec3 center,axis,radial_x,radial_y; // Part coordinates, native +Z hand
    double radius{},axial_min{},axial_max{}; // extents relative to this circle
    std::variant<gear_geometry::Parameters,v_pulley_geometry::Parameters> parameters;
};
struct NativePitchResult {
    NativePitchIssue issue{NativePitchIssue::MissingReference};
    std::optional<NativePitchCircle> circle;
};
// Resolve an authored datum, not a proof of valid material or tooth contact.
// The caller owns source-generation and occurrence identity. Visibility is
// presentation only; suppression, rollback and lost placement invalidate entry.
// No file access, material calculation, source edits or display-curve fitting.
[[nodiscard]] NativePitchResult resolve_native_pitch_circle(const PartDocument&,
    const std::string& owner,const std::string& semantic_key,double linear_tolerance=1e-7);
}
