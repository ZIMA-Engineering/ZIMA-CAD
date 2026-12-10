#pragma once
#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/planar_motion_input.hpp>
namespace zima::assembly {
class SpatialMotionInput {
public:
    SpatialMotionInput(const AssemblySession&,PreparedSpatialMotion&,kernel::RigidTransform display_parent={});
    [[nodiscard]] bool select_joint(std::size_t);
    [[nodiscard]] std::optional<MotionInputHandle> handle(double radius) const;
    [[nodiscard]] std::optional<MotionInputHandle> handle(std::size_t joint,double radius) const;
    [[nodiscard]] bool begin(kernel::Vec3,kernel::Vec3,double radius,double radial_tolerance);
    [[nodiscard]] bool begin_center(kernel::Vec3 ray_origin,kernel::Vec3 ray_direction);
    [[nodiscard]] bool begin_point(std::size_t body,kernel::Vec3 local);
    [[nodiscard]] bool begin_frame_rotation(std::size_t body,const kernel::RigidTransform& local,
        std::size_t axis,kernel::Vec3 ray_origin,kernel::Vec3 ray_direction,double radius);
    [[nodiscard]] MotionInputResult move(kernel::Vec3,kernel::Vec3);
    [[nodiscard]] bool finish(bool cancel);
    [[nodiscard]] bool active() const {return saved_.has_value();}
    void set_increments(double linear_mm,double angular_radians);
private:
    const AssemblySession* session_;
    PreparedSpatialMotion* motion_;
    kernel::RigidTransform parent_;
    std::size_t joint_{};
    MotionInputHandle frame_;
    std::optional<PreparedSpatialMotion::PoseCheckpoint> saved_;
    double radial_tolerance_{},last_{};
    bool anchored_{};
    double linear_increment_{},angular_increment_{};
    ManualMotionStep step_;
    bool center_drag_{};
    bool frame_rotation_drag_{};
    double frame_angle_{};
    kernel::RigidTransform frame_local_,frame_start_;
    kernel::Vec3 center_local_;
    std::size_t point_body_{};
};
}
