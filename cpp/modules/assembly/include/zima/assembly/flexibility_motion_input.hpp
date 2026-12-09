#pragma once
#include <zima/assembly/planar_motion_input.hpp>
#include <zima/document/body_flexibility.hpp>

namespace zima::assembly {
// One occurrence's transient Part input. Reuses the same exact camera-ray
// projection and winding rules as rigid joints; native values are mm/degrees.
class FlexibilityMotionInput {
public:
    FlexibilityMotionInput(document::PreparedBodyFlexibility&,kernel::RigidTransform display_parent={});
    [[nodiscard]] std::optional<MotionInputHandle> handle(double radius) const;
    [[nodiscard]] bool begin(kernel::Vec3,kernel::Vec3,double radius,double radial_tolerance);
    [[nodiscard]] MotionInputStatus move(kernel::Vec3,kernel::Vec3);
    [[nodiscard]] bool finish(bool cancel);
    [[nodiscard]] bool active() const {return saved_.has_value();}
    void set_increments(double linear_mm,double angular_degrees);
private:
    document::PreparedBodyFlexibility* motion_;
    kernel::RigidTransform parent_;
    MotionInputHandle frame_;
    std::optional<double> saved_;
    double radial_tolerance_{},last_{};
    bool anchored_{};
    double linear_increment_{},angular_increment_{};
    ManualMotionStep step_;
};
}
