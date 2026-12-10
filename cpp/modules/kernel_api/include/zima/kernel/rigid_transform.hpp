#pragma once
#include <zima/kernel/inertia.hpp>

namespace zima::kernel {

// Transient proper rigid motion. Row-major rotation, column vectors, native
// length units. Scale/unit conversion belongs to source publication, not here.
// Inverse rays retain their parameter and world-space tolerance. This type is
// shared by motion equations, reference queries and presentation.
struct RigidTransform {
    Matrix3 rotation{1,0,0,0,1,0,0,0,1};
    Vec3 translation{};
    [[nodiscard]] Vec3 direction(Vec3 p) const { return inertia_transform(rotation,p); }
    [[nodiscard]] Vec3 point(Vec3 p) const {
        p=direction(p);return {p.x+translation.x,p.y+translation.y,p.z+translation.z};
    }
    [[nodiscard]] Vec3 inverse_direction(Vec3 p) const {
        return {rotation[0]*p.x+rotation[3]*p.y+rotation[6]*p.z,
            rotation[1]*p.x+rotation[4]*p.y+rotation[7]*p.z,
            rotation[2]*p.x+rotation[5]*p.y+rotation[8]*p.z};
    }
    [[nodiscard]] Vec3 inverse_point(Vec3 p) const {
        return inverse_direction({p.x-translation.x,p.y-translation.y,p.z-translation.z});
    }
    [[nodiscard]] bool valid(double tolerance=1e-10) const {
        if(!std::isfinite(tolerance)||tolerance<=0||
            !std::isfinite(translation.x)||!std::isfinite(translation.y)||!std::isfinite(translation.z))return false;
        for(double r:rotation)if(!std::isfinite(r))return false;
        for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
            double dot=0;for(int k=0;k<3;++k)dot+=rotation[3*i+k]*rotation[3*j+k];
            if(std::abs(dot-(i==j?1.:0.))>tolerance)return false;
        }
        const auto& r=rotation;
        const double determinant=r[0]*(r[4]*r[8]-r[5]*r[7])-r[1]*(r[3]*r[8]-r[5]*r[6])+r[2]*(r[3]*r[7]-r[4]*r[6]);
        return std::abs(determinant-1.)<=tolerance;
    }
    // a * b applies b first. Nested motion deltas use parent * delta * parent^-1.
    [[nodiscard]] RigidTransform operator*(const RigidTransform& b) const {
        RigidTransform out;out.rotation={};
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)
            out.rotation[3*i+j]+=rotation[3*i+k]*b.rotation[3*k+j];
        out.translation=point(b.translation);return out;
    }
    [[nodiscard]] RigidTransform inverse() const {
        return {{rotation[0],rotation[3],rotation[6],rotation[1],rotation[4],rotation[7],rotation[2],rotation[5],rotation[8]},
            inverse_direction({-translation.x,-translation.y,-translation.z})};
    }
    bool operator==(const RigidTransform&) const = default;
};

} // namespace zima::kernel
