#pragma once
#include <zima/document/external_placement_source.hpp>
#include <string>
#include <set>
#include <optional>
#include <vector>
#include <array>
#include <charconv>
#include <string_view>

namespace zima::document {

enum class PlacementStationMode { None, Distance, Fraction };

// The signed radial side of an origin-to-curve distance. A companion plane,
// when present in the placement, supplies a covariant side through rotation.
// The last valid tangent/radial pair retains the free bearing through zero or
// removal of that companion. It is not a second positional constraint.
struct PerpendicularDistance {
    std::array<double,3> tangent{0.,0.,1.};
    std::array<double,3> direction{1.,0.,0.};
    std::optional<std::array<std::string,3>> plane_source;
    int plane_side{1};
    int last_nonzero_sign{1};
    bool operator==(const PerpendicularDistance&) const = default;
};

struct ConstructionReference {
    std::string instance_path;
    std::string owner_id;
    std::string semantic_key;
    double offset{};
    bool supports_offset{};
    std::string orientation_role{"none"};
    bool orientation_drives_rotation{};
    // True only for a reference that exists SOLELY to contribute a
    // FRONT/TOP direction (a genuine orientation-table entry: either the
    // separate mirrored twin of a Plane/Axis position row 0/1, or a
    // standalone pick made directly into the orientation table) --
    // matching Python's `position_role == "orientation_only"` in
    // `_solve_point_constraints()`. A Point container's automatically
    // oriented position reference (assign_automatic_orientation_role())
    // has orientation_drives_rotation == true but this stays false: it is
    // still the one-and-only copy of that reference and must keep
    // contributing its own position equation, exactly like Python's
    // `_ensure_automatic_orientation_roles()` never sets position_role on
    // it. Only the dedicated orientation-table copy is excluded from the
    // position solve.
    bool orientation_only{};
    // Inverts the resolved direction/normal derived from this reference
    // (Plane -> flips its normal/local-X axis; Axis -> flips its direction
    // vector) as a post-processing step AFTER placement_solve_position()/
    // the orientation-frame composition below has already solved the
    // position/direction from the reference geometry -- it never changes
    // the solving equations themselves. A Point reference carries this
    // field too (for a uniform, non-kind-specific reference model) but it
    // is always a no-op there: a point has no direction to invert. Angles/
    // rotations never reverse their sense with this flag. An Angle reference
    // uses the flipped source-plane normal as its zero direction; its positive
    // rotation still follows the fixed right-hand rule.
    bool flip{};
    bool offset_locked{};
    // Transient distance measured before confirming a newly selected reference.
    std::optional<double> measured_offset;
    // Interpret an original analytical face as its symmetry axis. The source
    // face identity remains unchanged; ordinary references retain their locus.
    bool use_axis{};
    // Transient first-click seed in the owning container's coordinate frame.
    // Consumed by reference entry, never serialized as reference identity.
    std::optional<std::array<double,3>> picked_position;
    // Explicit intersection branch, independent of normal/offset side. The
    // signed branch survives coincident roots at tangency. Source identities
    // bind its meaning to the defining references, never to a viewer index.
    int solution_branch{};
    std::vector<std::array<std::string,3>> branch_sources;
    // The second placement row can measure from a referenced point on a route.
    // Distance is stored in millimetres; Fraction is unitless.
    PlacementStationMode station_mode{PlacementStationMode::None};
    // A planar zero-direction reference around the unique positional cylinder
    // or axis. On a surface it positions the origin along the circumference;
    // on an axis it rotates the frame without changing the origin.
    // In this mode offset is an angle in degrees, not a distance. The source
    // plane's oriented normal (including flip) defines zero; positive values
    // always follow the right-hand rule about the cylinder's persisted axis.
    bool use_angle{};
    std::optional<PerpendicularDistance> perpendicular_distance;
    std::optional<ExternalPlacementSource> external_source;
    bool operator==(const ConstructionReference&) const = default;
};

// Native angular offsets retain their normal-based coordinate, including full
// turns. Interactive angles start on axis x oriented-plane-normal instead: this
// ray lies in the plane's direction. Keep the affine conversion at the editing
// boundary so existing frames, Relations and Family definitions do not move.
[[nodiscard]] inline double placement_reference_display_value(const ConstructionReference& reference) {
    return reference.offset - (reference.use_angle ? 90. : 0.);
}
[[nodiscard]] inline double placement_reference_stored_value(const ConstructionReference& reference, double displayed) {
    return displayed + (reference.use_angle ? 90. : 0.);
}
[[nodiscard]] inline double placement_dimension_stored_value(
    const std::vector<ConstructionReference>& references, std::string_view key, double displayed) {
    if (key.starts_with("parameter:")) key.remove_prefix(10);
    if (key.starts_with("placement:")) key.remove_prefix(10);
    constexpr std::string_view prefix{"reference_offset:"};
    if (!key.starts_with(prefix)) return displayed;
    key.remove_prefix(prefix.size());
    std::size_t index{};
    const auto [end, error] = std::from_chars(key.data(), key.data()+key.size(), index);
    if (error != std::errc{} || end != key.data()+key.size()) return displayed;
    for (const auto& reference : references) {
        if (reference.orientation_only || (reference.owner_id.empty() && reference.semantic_key.empty())) continue;
        if (index-- == 0) return placement_reference_stored_value(reference, displayed);
    }
    return displayed;
}

struct Placement {
    // Resolved container origin, either entered directly (no references) or
    // solved from `references` below, exactly as ConstructionObject does for
    // a standalone Point.
    double x{};
    double y{};
    double z{};
    // Resolved final orientation actually applied to the container's local
    // frame: the FRONT/TOP reference frame (when present) composed with the
    // manual rotation_offset_* correction below. When no orientation
    // reference is set this equals the manual offset unchanged.
    double rotation_x{};
    double rotation_y{};
    double rotation_z{};
    // Persisted absolute Euler parameters. A valid orientation reference
    // overwrites every component it constrains; the one remaining free local
    // component stays user-editable until another independent reference
    // constrains it. Consequently the disabled Absolute fields show stored
    // data, not a transient UI-only preview.
    double absolute_rotation_x{};
    double absolute_rotation_y{};
    double absolute_rotation_z{};
    bool orientation_back{};
    int orientation_quarter_turns{};
    // Manual RX/RY/RZ correction the user edits directly; combined on top of
    // any FRONT/TOP reference frame during resolve_placement().
    double rotation_offset_x{};
    double rotation_offset_y{};
    double rotation_offset_z{};
    // Universal container placement references: entries with
    // orientation_drives_rotation == false position the origin (same
    // point/axis/plane equation solve as ConstructionDefinition::PointReference);
    // entries with orientation_drives_rotation == true and orientation_role
    // "front"/"top" orient the container's local frame.
    std::vector<ConstructionReference> references;
    bool reference_valid{true};
    std::set<std::string> value_locks;
    bool operator==(const Placement&) const = default;
};

} // namespace zima::document
