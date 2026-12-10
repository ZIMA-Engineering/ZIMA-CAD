#pragma once
#include <zima/assembly/planar_motion.hpp>
#include <zima/assembly/manual_motion_step.hpp>

namespace zima::assembly {

struct MotionInputHandle {
    kernel::Vec3 center, position, normal, direction;
    bool angular{};
    // Derived presentation values: radians for angular controls, mm otherwise.
    double value{};
    std::optional<double> lower,upper;
};
enum class MotionInputStatus { Moved, Unchanged, AtLimit, Rejected, InvalidRay, SourceChanged, Inactive };
struct MotionInputResult {
    MotionInputStatus status{MotionInputStatus::Inactive};
    mechanisms::MotionResult solve;
};
// Shared exact camera-ray projection for planar and spatial scalar controls.
[[nodiscard]] std::optional<double> sample_motion_input(const MotionInputHandle&,
    double radial_tolerance,kernel::Vec3 ray_origin,kernel::Vec3 ray_direction);

// Transient scalar input, not a native mate editor. View rays use exact joint
// anchors and a frozen drag frame. No mesh/OCCT work or construction writes.
// Session/controller must outlive this input. The owner ends a gesture before
// replacing the session, source or display parent frame.
class PlanarMotionInput {
public:
    PlanarMotionInput(const AssemblySession&,PreparedPlanarMotion&,kernel::RigidTransform display_parent={});
    [[nodiscard]] std::optional<MotionInputHandle> handle(double radius) const;
    [[nodiscard]] bool begin(kernel::Vec3 ray_origin,kernel::Vec3 ray_direction,double radius,double radial_tolerance);
    [[nodiscard]] MotionInputResult move(kernel::Vec3 ray_origin,kernel::Vec3 ray_direction);
    // Cancel restores the exact accepted drag-start pose, without solving back.
    // Stale source changes reject restoration and leave the last pose untouched.
    [[nodiscard]] bool finish(bool cancel);
    [[nodiscard]] bool active() const { return saved_.has_value(); }
    void set_increments(double linear_mm,double angular_radians);
private:
    [[nodiscard]] std::optional<double> sample(kernel::Vec3,kernel::Vec3) const;
    const AssemblySession* session_;
    PreparedPlanarMotion* motion_;
    kernel::RigidTransform parent_;
    std::optional<PreparedPlanarMotion::PoseCheckpoint> saved_;
    MotionInputHandle frame_;
    double radial_tolerance_{},last_{},sense_{1};
    bool anchored_{};
    double linear_increment_{},angular_increment_{};
    ManualMotionStep step_;
};
} // namespace zima::assembly
