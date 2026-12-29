#pragma once

#include <array>
#include <functional>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace zima::mechanisms {

using Point2 = std::array<double, 2>;

// Transient kinematics only. This module owns no CAD document or persisted mate.
// An adapter must supply exact authored anchors in each rigid component's frame.
struct PlanarPose {
    Point2 origin{}; // millimetres in the mechanism plane
    double angle{}; // unwrapped radians
    [[nodiscard]] Point2 point(Point2 local) const;
    bool operator==(const PlanarPose&) const = default;
};

struct PlanarBody {
    std::string id;
    PlanarPose construction;
    bool grounded{};
};

struct BodyPoint {
    std::size_t body{};
    Point2 local{};
};

enum class JointKind { Revolute, Prismatic };

struct PlanarJoint {
    std::string id;
    JointKind kind{JointKind::Revolute};
    BodyPoint first;
    BodyPoint second;
    Point2 axis{1, 0}; // prismatic axis, in the first body's local frame
    double relative_angle{}; // prismatic orientation, radians
    std::optional<double> lower;
    std::optional<double> upper;
};

// Preserve the construction side of an exact oriented triangle. For a four-bar
// use crank endpoint A, ground pivot D and coupler endpoint B. Stop at collinearity.
struct PlanarBranch {
    BodyPoint first;
    BodyPoint second;
    BodyPoint third;
};

// The support anchor coincides with the point in the construction pose.
// Projection onto the motion plane leaves zero, one or two scalar equations.
struct PlanarPointSupport {
    BodyPoint anchor,point;
    std::vector<Point2> normals;
    std::function<bool(Point2)> within_trim;
};

struct PlanarDefinition {
    std::vector<PlanarBody> bodies;
    std::vector<PlanarJoint> joints;
    std::size_t driven_joint{};
    std::vector<PlanarBranch> branches;
    double length_scale{100}; // explicit normalization, mm
    double position_tolerance{1e-8}; // original, unscaled equations, mm
    double angle_tolerance{1e-10}; // radians
    std::vector<PlanarPointSupport> contacts;
};

enum class MotionStatus {
    Valid,
    LimitReached,
    Singular,
    BranchBoundary,
    NoConvergence,
    InputTooLarge,
    InvalidInput
};

struct MotionResult {
    MotionStatus status{MotionStatus::Valid};
    std::size_t iterations{};
    std::size_t steps{};
    double position_error{};
    double angle_error{};
    [[nodiscard]] bool valid() const { return status == MotionStatus::Valid; }
};

// One grounded connected planar mechanism, one scalar drive. All joint equations
// are solved simultaneously. Failure leaves the previous accepted pose/input
// intact. Construction poses are immutable; reset restores them exactly.
class PlanarMechanism {
public:
    // Opaque accepted state for canceling an interaction without another solve.
    // Only its originating immutable preparation may restore it.
    class PoseCheckpoint {
        friend class PlanarMechanism;
        PoseCheckpoint(const PlanarMechanism* owner, std::vector<PlanarPose> poses, double input)
            : owner_(owner), poses_(std::move(poses)), input_(input) {}
        const PlanarMechanism* owner_;
        std::vector<PlanarPose> poses_;
        double input_;
    };
    explicit PlanarMechanism(PlanarDefinition definition);
    [[nodiscard]] MotionResult move_to(double input);
    [[nodiscard]] PoseCheckpoint capture_pose() const { return {this, poses_, input_}; }
    [[nodiscard]] bool restore_pose(const PoseCheckpoint&);
    void reset();
    [[nodiscard]] double input() const { return input_; }
    [[nodiscard]] const std::vector<PlanarPose>& poses() const { return poses_; }
    [[nodiscard]] const PlanarDefinition& definition() const { return definition_; }
    [[nodiscard]] double coordinate(std::size_t joint) const;

private:
    struct Evaluation {
        std::vector<double> residual;
        std::vector<double> jacobian;
        double position_error{}, angle_error{};
    };
    void evaluate(const std::vector<PlanarPose>& poses, double input, Evaluation& out) const;
    [[nodiscard]] MotionStatus admissible(const std::vector<PlanarPose>& poses) const;
    [[nodiscard]] double coordinate(const std::vector<PlanarPose>& poses, std::size_t joint) const;
    [[nodiscard]] MotionResult step(std::vector<PlanarPose>& poses, double target);

    PlanarDefinition definition_;
    std::vector<PlanarPose> poses_;
    std::vector<int> columns_;
    std::vector<int> branch_sides_;
    std::size_t variables_{};
    double input_{};
    Evaluation evaluation_, trial_evaluation_;
    std::vector<double> qr_, rhs_, correction_, reflector_;
    std::vector<std::size_t> permutation_;
};

} // namespace zima::mechanisms
