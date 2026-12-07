#pragma once
#include <zima/kernel/rigid_transform.hpp>
#include <zima/viewer/picking.hpp>
#include <span>

namespace zima::viewer {

// Immutable calculated display publication, prepared once and shareable between
// repeated occurrences. References remain relative to this publication. The
// caller must relinquish mutable aliases, and replace preparation after source
// geometry changes. No tessellation becomes a native CAD support definition.
class RigidSceneGeometry {
public:
    explicit RigidSceneGeometry(std::shared_ptr<const kernel::ViewerMesh>);
    [[nodiscard]] const kernel::ViewerMesh& mesh() const { return *mesh_; }
    [[nodiscard]] const PickingIndex& index() const { return index_; }
    [[nodiscard]] const kernel::ModelEnvelope& bounds() const { return bounds_; }
private:
    std::shared_ptr<const kernel::ViewerMesh> mesh_;
    PickingIndex index_;
    kernel::ModelEnvelope bounds_;
};

struct RigidSceneInstance {
    // Native length-prefixed occurrence path, composed with relative source
    // paths only on returned hits. Identical source IDs never merge instances.
    std::string instance_path;
    std::shared_ptr<const RigidSceneGeometry> geometry;
    kernel::RigidTransform construction;
};

template<class Candidate> struct RigidSceneHit {
    std::size_t instance{};
    Candidate candidate; // Original geometry index; reference has full path.
};

// Low-level preparation for the common View picker and instance renderer. This
// does not install a second command picker or replace its ordered candidate list.
// Primitive hits deliberately retain hidden rear surfaces for the caller's
// common visibility/cycling policy. Appearance and command filters are separate.
class RigidScene {
public:
    explicit RigidScene(std::vector<RigidSceneInstance>);
    // Prepared GPU resources refer to this immutable instance layout.
    RigidScene(const RigidScene&)=delete;
    RigidScene& operator=(const RigidScene&)=delete;
    RigidScene(RigidScene&&)=delete;
    RigidScene& operator=(RigidScene&&)=delete;
    [[nodiscard]] const std::vector<RigidSceneInstance>& instances() const { return instances_; }
    [[nodiscard]] const std::vector<kernel::RigidTransform>& poses() const { return poses_; }
    // Complete absolute poses in instance order. Atomic on invalid input; an
    // unchanged update leaves revision unchanged. Neither mesh nor BVH changes.
    [[nodiscard]] bool set_poses(std::span<const kernel::RigidTransform>);
    void reset();
    [[nodiscard]] std::uint64_t revision() const { return revision_; }
    // Conservative transformed source bounds, not a physical measurement.
    [[nodiscard]] kernel::ModelEnvelope bounds() const;
    [[nodiscard]] std::vector<RigidSceneHit<PickCandidate>> faces(kernel::Vec3 origin,kernel::Vec3 direction) const;
    [[nodiscard]] std::vector<RigidSceneHit<EdgePickCandidate>> edges(kernel::Vec3 origin,kernel::Vec3 direction,double tolerance) const;
    [[nodiscard]] std::vector<RigidSceneHit<VertexPickCandidate>> points(kernel::Vec3 origin,kernel::Vec3 direction,double tolerance) const;
    [[nodiscard]] std::vector<RigidSceneHit<AxisPickCandidate>> axes(kernel::Vec3 origin,kernel::Vec3 direction,double tolerance) const;
private:
    std::vector<RigidSceneInstance> instances_;
    std::vector<kernel::RigidTransform> poses_;
    std::uint64_t revision_{};
};

} // namespace zima::viewer
