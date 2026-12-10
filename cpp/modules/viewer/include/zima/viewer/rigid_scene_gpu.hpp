#pragma once
#include <zima/viewer/rigid_scene.hpp>
#include <memory>

namespace zima::viewer {

// GPU instance matrices only: the existing renderer still owns material,
// geometry, depth, lines and selection passes. One batch per shared source.
// Prepare/destroy with its owning OpenGL context current. Scene must outlive it.
// No scene geometry is copied or uploaded by this class.
class RigidSceneGpuInstances {
public:
    explicit RigidSceneGpuInstances(const RigidScene&);
    ~RigidSceneGpuInstances();
    RigidSceneGpuInstances(const RigidSceneGpuInstances&)=delete;
    RigidSceneGpuInstances& operator=(const RigidSceneGpuInstances&)=delete;
    void synchronize();
    [[nodiscard]] std::size_t batch_count() const;
    [[nodiscard]] const RigidSceneGeometry& geometry(std::size_t batch) const;
    [[nodiscard]] std::size_t instance_count(std::size_t batch) const;
    // Four consecutive vec4 attributes supply a column-major mat4. Caller binds
    // its VAO/program and immutable geometry, then issues an instanced draw.
    void bind(std::size_t batch,unsigned first_attribute);
    void release(unsigned first_attribute);
    [[nodiscard]] std::size_t upload_bytes() const;
    [[nodiscard]] std::size_t upload_calls() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace zima::viewer
