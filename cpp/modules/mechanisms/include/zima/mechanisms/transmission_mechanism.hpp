#pragma once
#include <zima/mechanisms/planar_mechanism.hpp>
#include <zima/kernel/rigid_transform.hpp>

namespace zima::mechanisms {

struct TransmissionBody {
    std::string id;
    kernel::RigidTransform construction;
    bool grounded{};
};

// An explicit spatial bearing/guide, not a scalar relation posing as a joint.
// The parent owns the exact axis. At construction, the complete relative frame
// is retained; motion changes only the permitted angle or axial displacement.
struct TransmissionJoint {
    std::string id;
    JointKind kind{JointKind::Revolute};
    std::size_t parent{}, child{};
    kernel::Vec3 point, direction{0,0,1}; // parent-local exact axis
    double construction_coordinate{}; // unwrapped radians or millimetres
    std::optional<double> lower, upper;
    bool fixed{}; // Explicit rigid attachment; no exposed input coordinate.
};

enum class TransmissionCouplingKind { RotationRatio, Screw };
struct TransmissionCoupling {
    std::string id;
    TransmissionCouplingKind kind{TransmissionCouplingKind::RotationRatio};
    std::size_t first{}, second{};
    // RotationRatio: signed second/first angular rate in the selected axes.
    // Screw: positive lead in mm/revolution; first is rotary, second is linear.
    // The prepared screw rate also includes handedness and the selected axes'
    // relative direction. Lead is pitch * starts for a multi-start thread.
    double value{1};
    int handedness{1}; // +1 right-handed, -1 left-handed (Screw only)
};

struct TransmissionDefinition {
    std::vector<TransmissionBody> bodies;
    std::vector<TransmissionJoint> joints;
    std::vector<TransmissionCoupling> couplings;
    std::size_t driven_joint{};
    double position_tolerance{1e-8};
    double angle_tolerance{1e-10};
    // Articulated chains expose each uncoupled coordinate. The single-drive
    // transmission contract keeps rejecting extra freedoms by default.
    bool independent_inputs{};
    // Prepared in body-local frames by the assembly adapter. Check the
    // complete coupled trial before publishing any joint coordinate.
    using Frames=std::vector<kernel::RigidTransform>;
    std::vector<std::function<bool(const Frames&,const Frames&)>> contacts;
    [[nodiscard]] bool contacts_satisfied(const Frames& from,const Frames& poses) const {
        for(const auto& contact:contacts)if(!contact(from,poses))return false;
        return true;
    }
};

struct MotionCoordinateLimits {
    std::optional<double> lower, upper;
};

// Grounded spatial forests with optional constant-ratio transmissions,
// or one spherical four-revolute loop with rigid attachments. Other cycles
// and missing supports are rejected during preparation.
// Per-input work is O(joints + couplings), allocation-free, and atomic on error.
class TransmissionMechanism {
public:
    class PoseCheckpoint {
        friend class TransmissionMechanism;
        PoseCheckpoint(const TransmissionMechanism* owner,
                std::vector<kernel::RigidTransform> poses, std::vector<double> coordinates)
            : owner_(owner), poses_(std::move(poses)), coordinates_(std::move(coordinates)) {}
        const TransmissionMechanism* owner_;
        std::vector<kernel::RigidTransform> poses_;
        std::vector<double> coordinates_;
    };
    explicit TransmissionMechanism(TransmissionDefinition);
    TransmissionMechanism(const TransmissionMechanism&) = delete;
    TransmissionMechanism& operator=(const TransmissionMechanism&) = delete;
    [[nodiscard]] MotionResult move_to(double input);
    [[nodiscard]] MotionResult move_joint(std::size_t joint,double input);
    // Position-only inverse kinematics. A ray target constrains its two
    // transverse coordinates, preserving depth continuation while dragging.
    // Unreachable requests leave the accepted pose and all coordinates intact.
    [[nodiscard]] MotionResult move_point(std::size_t body,kernel::Vec3 local,
        kernel::Vec3 target,std::optional<kernel::Vec3> ray_direction = {});
    // Both the point and its complete orientation are constrained. A ray
    // releases only target depth, never any orientation equation.
    [[nodiscard]] MotionResult move_frame(std::size_t body,const kernel::RigidTransform& local,
        const kernel::RigidTransform& target,std::optional<kernel::Vec3> ray_direction = {});
    [[nodiscard]] PoseCheckpoint capture_pose() const { return {this,poses_,coordinates_}; }
    // Reuse one command-owned checkpoint without per-frame allocations.
    [[nodiscard]] bool capture_pose(PoseCheckpoint&) const;
    [[nodiscard]] bool restore_pose(const PoseCheckpoint&);
    void reset();
    [[nodiscard]] double input() const { return coordinates_[definition_.driven_joint]; }
    [[nodiscard]] double coordinate(std::size_t joint) const { return coordinates_.at(joint); }
    // Intersection of every authored stop in this coordinate's ratio group.
    [[nodiscard]] const MotionCoordinateLimits& limits(std::size_t joint) const { return limits_.at(joint); }
    [[nodiscard]] const auto& poses() const { return poses_; }
    [[nodiscard]] const auto& definition() const { return definition_; }
private:
    [[nodiscard]] MotionResult move_target(std::size_t body,kernel::Vec3 local,kernel::Vec3 target,
        std::optional<kernel::Vec3> ray,std::optional<std::array<double,9>> rotation);
    struct SphericalLoop {
        // Joint i connects link i to link (i+1) mod 4, in either direction.
        std::array<std::size_t,4> joint{},link{};
        std::array<kernel::Vec3,4> axis{};
        kernel::Vec3 center{};
    };
    void prepare_spherical();
    MotionResult move_spherical(std::size_t,double);
    bool spherical_rates();
    std::optional<SphericalLoop> spherical_;
    TransmissionDefinition definition_;
    std::vector<std::size_t> order_;
    std::vector<std::size_t> input_groups_;
    std::vector<MotionCoordinateLimits> limits_;
    std::vector<double> rates_, coupling_rates_, coordinates_, trial_coordinates_;
    std::vector<kernel::RigidTransform> relative_, poses_, trial_poses_;
    std::vector<std::size_t> incoming_;
    std::vector<kernel::Vec3> point_jacobian_;
    std::vector<kernel::Vec3> angular_jacobian_;
    std::vector<double> point_steps_;
    std::optional<PoseCheckpoint> point_start_,point_iteration_;
};

} // namespace zima::mechanisms
