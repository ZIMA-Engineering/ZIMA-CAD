#pragma once
#include <zima/assembly/planar_motion.hpp>
#include <zima/mechanisms/transmission_mechanism.hpp>
#include <zima/document/body_flexibility.hpp>
#include <span>

namespace zima::assembly {
struct CamProfile;
// Borrowed authoritative native source; its owner must outlive this motion.
// The signed dimensionless ratio relates a relative joint coordinate to a
// Part input of the same quantity (mm/mm or degrees/degrees).
struct FlexibleMotionSource : MechanismFlexibilityBinding {
    const document::DocumentSession* source{};
};
struct PitchMotionSource {
    std::string coupling_id;
    bool second{};
    const document::DocumentSession* source{};
};
struct FollowerSources {
    const document::DocumentSession *point{}, *path{};
};
struct PreparedHoseEnds {
    std::size_t hose{},first{},last{};
};
struct PreparedFlexibleOccurrence {
    std::string occurrence_id,definition_id,input_id,body_id;
    std::size_t joint{};
    double factor{},construction_coordinate{};
    std::unique_ptr<document::PreparedBodyFlexibility> motion;
    std::optional<PreparedHoseEnds> ends;
};
// Native spatial bearings and rigid attachments use the shared transmission
// evaluator. Preparation resolves exact references; motion never solves mates,
// rebuilds the scene or mutates a source Part/Assembly.
enum class DerivedJointKind { Fixed, Revolute, Prismatic, Cylindrical, Spherical };
struct DerivedMotionJoint {
    std::string id, occurrence_id;
    std::string row_id;
    DerivedJointKind kind{};
    std::size_t control_joint{}, child{};
    std::vector<std::size_t> coordinates;
};
class PreparedSpatialMotion {
public:
    PreparedSpatialMotion(const AssemblySession&,const std::string& mechanism_id,
        std::span<const FlexibleMotionSource> flexibility = {}, bool infer_placement = false,
        std::span<const PitchMotionSource> pitch_sources = {}, FollowerSources sources = {});
    [[nodiscard]] bool source_current(const AssemblySession&) const;
    [[nodiscard]] AssemblyMotionResult move_joint(const AssemblySession&,std::size_t,double);
    [[nodiscard]] AssemblyMotionResult move_point(const AssemblySession&,std::size_t body,
        kernel::Vec3 local,kernel::Vec3 target,std::optional<kernel::Vec3> ray_direction = {});
    [[nodiscard]] AssemblyMotionResult move_frame(const AssemblySession&,std::size_t body,
        const kernel::RigidTransform& local,const kernel::RigidTransform& target,
        std::optional<kernel::Vec3> ray_direction = {});
    struct PoseCheckpoint {
        mechanisms::TransmissionMechanism::PoseCheckpoint rigid;
        std::vector<mechanisms::HoseRoll> rolls;
    };
    [[nodiscard]] PoseCheckpoint capture_pose() const {return {mechanism_->capture_pose(),rolls_};}
    [[nodiscard]] bool capture_pose(PoseCheckpoint& saved) const {
        if(!mechanism_->capture_pose(saved.rigid))return false;
        saved.rolls=rolls_;return true;
    }
    [[nodiscard]] bool restore_pose(const AssemblySession&,const PoseCheckpoint&);
    void reset();
    [[nodiscard]] double input() const {return mechanism_->input();}
    [[nodiscard]] double coordinate(std::size_t i) const {return mechanism_->coordinate(i);}
    [[nodiscard]] const auto& limits(std::size_t i) const {return mechanism_->limits(i);}
    [[nodiscard]] const auto& definition() const {return mechanism_->definition();}
    [[nodiscard]] AssemblyMotionResult move_to(const AssemblySession& s,double x){return move_joint(s,definition().driven_joint,x);}
    [[nodiscard]] const auto& body_poses() const {return mechanism_->poses();}
    [[nodiscard]] std::span<const std::vector<kernel::Vec3>> guide_strokes() const;
    [[nodiscard]] kernel::RigidTransform guide_frame() const;
    [[nodiscard]] std::optional<std::pair<std::size_t,kernel::Vec3>> guide_point() const {
        if(!follower_)return {};
        return std::pair{follower_->body,follower_->local};
    }
    [[nodiscard]] const auto& poses() const {return poses_;}
    [[nodiscard]] bool hose_blocked() const {return hose_blocked_;}
    [[nodiscard]] const auto& flexible_occurrences() const {return flexible_;}
    [[nodiscard]] const auto& derived_joints() const {return derived_;}
    [[nodiscard]] PlanarMechanismDefinition derived_definition() const;
private:
    struct Follower {
        std::size_t body{};
        std::optional<std::size_t> carrier,slider;
        std::shared_ptr<const CamProfile> cam;
        double contact_side{1.};
        kernel::Vec3 local;
        std::vector<kernel::BSplineGeometry> path;
        std::vector<std::vector<kernel::Vec3>> strokes;
        [[nodiscard]] std::optional<kernel::Vec3> project(kernel::Vec3 target,
            kernel::Vec3 current,std::optional<kernel::Vec3> ray={}) const;
    };
    std::optional<Follower> follower_;
    void prepare_follower(const AssemblyDocument&,const MechanismFollower&,FollowerSources);
    [[nodiscard]] bool on_path() const;
    [[nodiscard]] std::optional<double> cam_travel(double side) const;
    [[nodiscard]] bool follow_carrier();
    std::optional<MechanismFollower> prepare_placement_motion(const AssemblyDocument&,const PlanarMechanismDefinition&);
    void update_poses();
    [[nodiscard]] bool update_flexibility();
    void restore_flexibility();
    void rollback_pose();
    const AssemblySession* session_{};
    const AssemblyDocument* document_{};
    std::uint64_t generation_{};
    std::string document_id_;
    std::string mechanism_id_;
    std::unique_ptr<mechanisms::TransmissionMechanism> mechanism_;
    std::vector<OccurrenceMotionPose> poses_;
    std::vector<mechanisms::HoseRoll> rolls_;
    bool hose_blocked_{};
    std::vector<PreparedFlexibleOccurrence> flexible_;
    std::vector<DerivedMotionJoint> derived_;
    std::vector<std::pair<const document::DocumentSession*,std::uint64_t>> source_generations_;
    std::optional<PoseCheckpoint> checkpoint_;
};
}
