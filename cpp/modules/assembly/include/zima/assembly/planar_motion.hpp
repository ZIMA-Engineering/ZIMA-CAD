#pragma once
#include <zima/assembly/assembly_session.hpp>
#include <zima/mechanisms/planar_mechanism.hpp>
#include <zima/kernel/rigid_transform.hpp>
#include <memory>
#include <stdexcept>

namespace zima::assembly {

enum class MotionPreparationIssue {
    MissingDefinition, MissingComponent, MissingReference, UnsupportedReference,
    InvalidFrame, InvalidGrounding, UnreleasedConstraint, BranchMismatch, InvalidDefinition
};

// Structured native diagnostics. A future UI must translate the issue, retaining
// the authored identity separately; these diagnostic strings are not UI labels.
class MotionPreparationError : public std::runtime_error {
public:
    MotionPreparationError(MotionPreparationIssue issue, std::string identity);
    MotionPreparationIssue issue;
    std::string identity;
};

// Rigid delta from the current construction scene to the motion scene, expressed
// in the immediate owning Assembly. Compose outside this frame for nested display.
// This transforms exact references as well as positions/normals, without changing
// the source packet or converting the transient rotation back to Euler angles.
struct OccurrenceMotionPose : kernel::RigidTransform {
    explicit OccurrenceMotionPose(std::string id) : occurrence_id(std::move(id)) {}
    std::string occurrence_id;
    bool operator==(const OccurrenceMotionPose&) const = default;
};

struct AssemblyMotionResult {
    bool source_changed{};
    mechanisms::MotionResult motion;
    [[nodiscard]] bool valid() const { return !source_changed && motion.valid(); }
};

// Preparation resolves exact native references once. Motion only evaluates the
// planar equations and updates this small transform vector. No document commit,
// mate solve, scene construction or body calculation occurs per motion step.
// The originating session must outlive the preparation. Changes to its geometric
// generation invalidate preparation; appearance-only publication does not.
class PreparedPlanarMotion {
public:
    PreparedPlanarMotion(const AssemblySession&, const std::string& mechanism_id);
    [[nodiscard]] bool source_current(const AssemblySession&) const;
    [[nodiscard]] AssemblyMotionResult move_to(const AssemblySession&, double input);
    using PoseCheckpoint = mechanisms::PlanarMechanism::PoseCheckpoint;
    [[nodiscard]] PoseCheckpoint capture_pose() const { return mechanism_->capture_pose(); }
    [[nodiscard]] bool restore_pose(const AssemblySession&, const PoseCheckpoint&);
    [[nodiscard]] const std::vector<mechanisms::PlanarPose>& planar_poses() const { return mechanism_->poses(); }
    // Exact mechanism-plane frame in the owning Assembly, independent of display.
    [[nodiscard]] kernel::RigidTransform plane_frame() const {
        return {{x_axis_.x,y_axis_.x,normal_.x,x_axis_.y,y_axis_.y,normal_.y,x_axis_.z,y_axis_.z,normal_.z},origin_};
    }
    void reset();
    [[nodiscard]] double input() const { return mechanism_->input(); }
    [[nodiscard]] double coordinate(std::size_t joint) const { return mechanism_->coordinate(joint); }
    [[nodiscard]] const mechanisms::PlanarDefinition& definition() const { return mechanism_->definition(); }
    [[nodiscard]] const std::vector<OccurrenceMotionPose>& poses() const { return poses_; }

private:
    void update_poses();
    const AssemblySession* session_{};
    const AssemblyDocument* document_{};
    std::uint64_t generation_{};
    std::string document_id_;
    kernel::Vec3 origin_, x_axis_, y_axis_, normal_;
    std::unique_ptr<mechanisms::PlanarMechanism> mechanism_;
    std::vector<OccurrenceMotionPose> poses_;
};

} // namespace zima::assembly
