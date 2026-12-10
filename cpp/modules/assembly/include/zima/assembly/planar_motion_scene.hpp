#pragma once
#include <zima/assembly/planar_motion.hpp>
#include <zima/viewer/rigid_scene.hpp>

namespace zima::assembly {

// Calculated component packets for the immediate owning Assembly. Shared native
// snapshots are retained by aliasing ownership; neither Part vertices nor nested
// source packets are flattened/copied per frame. Authored Assembly helpers,
// built-in Part origins and parent passive context remain separate View layers.
// Session and motion controller must outlive this preparation. No native writes.
class PreparedPlanarMotionScene {
public:
    PreparedPlanarMotionScene(const AssemblySession&,const PreparedPlanarMotion&,
        kernel::RigidTransform display_parent={},std::string display_owner_path={});
    [[nodiscard]] const viewer::RigidScene& scene() const { return *scene_; }
    // Consume an accepted motion pose; source/definition changes reject reuse and
    // leave the last accepted display untouched. This does not solve a mechanism.
    [[nodiscard]] bool synchronize(const AssemblySession&,const PreparedPlanarMotion&);
private:
    const PreparedPlanarMotion* motion_{};
    kernel::RigidTransform parent_;
    std::vector<kernel::RigidTransform> local_construction_,pending_;
    std::vector<std::optional<std::size_t>> motion_indices_;
    std::unique_ptr<viewer::RigidScene> scene_;
};

} // namespace zima::assembly
