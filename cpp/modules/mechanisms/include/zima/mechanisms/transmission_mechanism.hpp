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
};

// One independent coordinate, exact constant-ratio transmissions and a forest
// of explicitly grounded spatial bearings/guides. Preparation rejects free
// coordinates, conflicting ratios, body loops and missing support. It does not
// silently ground a body or solve arbitrary closed spatial linkages/contact.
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
    [[nodiscard]] PoseCheckpoint capture_pose() const { return {this,poses_,coordinates_}; }
    [[nodiscard]] bool restore_pose(const PoseCheckpoint&);
    void reset();
    [[nodiscard]] double input() const { return coordinates_[definition_.driven_joint]; }
    [[nodiscard]] double coordinate(std::size_t joint) const { return coordinates_.at(joint); }
    [[nodiscard]] const auto& poses() const { return poses_; }
    [[nodiscard]] const auto& definition() const { return definition_; }
private:
    TransmissionDefinition definition_;
    std::vector<std::size_t> order_;
    std::vector<double> rates_, coupling_rates_, coordinates_, trial_coordinates_;
    std::vector<kernel::RigidTransform> relative_, poses_, trial_poses_;
};

} // namespace zima::mechanisms
