#pragma once
#include <zima/kernel/rigid_transform.hpp>
#include <zima/mechanisms/coil_section_field.hpp>
#include <array>
#include <optional>
#include <memory>
#include <vector>

namespace zima::mechanisms {

enum class FlexibilityKind { HelicalSpring, LeafSpring, SpiralSpring, Hose };
struct HosePath;
// Unwrapped section rotation on the two ends and adjacent spans.
// This history belongs to one motion session, never to the source Part.
using HoseRoll=std::array<double,4>;
class PreparedHose;
enum class FlexibilityRole { Fixed, Deforming, Moving };

// Kinematic display definition. Local X runs from the fixed attachment to the
// moving attachment. A leaf bends in local XY about local Z. Coordinates are
// signed millimetres for a helical spring and signed degrees for a leaf or
// flat spiral. A spiral uses its rotation axis and two terminal radii.
struct SpiralMotion {
    double fixed_radius{},moving_radius{};
    kernel::Vec3 moving;
};
struct FlexibilityDefinition {
    FlexibilityKind kind{FlexibilityKind::HelicalSpring};
    kernel::RigidTransform frame;
    double length{};
    std::optional<double> lower,upper;
    std::optional<SpiralMotion> spiral;
    std::shared_ptr<const HosePath> hose;
    double linear_tolerance{.001};
};
struct FlexibilitySample {
    kernel::Vec3 point,normal;
    FlexibilityRole role{FlexibilityRole::Deforming};
};
struct FlexibilityResult {
    bool valid{};
    bool at_limit{};
    double coordinate{};
};

// Prepared final-region samples, never a substitute for nominal BRep geometry.
// The caller resolves the roles from stable authored feature/face ancestry and
// verifies shared interfaces before preparation. Source changes discard this
// object. Repeated occurrences may share the source and own separate instances.
// No per-frame allocations, topology reconstruction or solid calculation.
class PreparedFlexibility {
public:
    PreparedFlexibility(FlexibilityDefinition,std::vector<FlexibilitySample>,std::vector<CoilSectionWeight> = {});
    // Both motions are deltas from construction, expressed in the Part frame.
    [[nodiscard]] FlexibilityResult move_ends(const kernel::RigidTransform& first,const kernel::RigidTransform& last,HoseRoll* roll=nullptr);
    [[nodiscard]] FlexibilityResult move_to(double coordinate);
    void reset();
    [[nodiscard]] double coordinate() const { return coordinate_; }
    [[nodiscard]] const auto& samples() const { return output_; }
    [[nodiscard]] kernel::RigidTransform moving_attachment() const { return attachment_; }
    [[nodiscard]] const auto& definition() const { return definition_; }
    [[nodiscard]] bool preserves_coil_sections() const { return !coil_sections_.empty(); }
private:
    FlexibilityDefinition definition_;
    std::vector<FlexibilitySample> source_,local_,output_,trial_;
    std::vector<CoilSectionWeight> coil_sections_;
    kernel::RigidTransform attachment_;
    double coordinate_{};
    std::shared_ptr<const PreparedHose> hose_;
};

} // namespace zima::mechanisms
