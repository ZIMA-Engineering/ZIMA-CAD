#pragma once
#include <zima/document/feature_parameters.hpp>
#include <zima/kernel/dimension_layout.hpp>

namespace zima::document {
[[nodiscard]] std::optional<kernel::ViewerAxis> feature_rotation_axis_source(
    const ConstructionReference&,const kernel::ViewerReferenceGeometry&,double linear_tolerance);

inline bool same_rotation_axis(kernel::Vec3 a,kernel::Vec3 u,kernel::Vec3 b,kernel::Vec3 v) {
    using namespace kernel;
    u=dimension_unit(u);v=dimension_unit(v);
    const auto offset=dimension_cross(dimension_sub(b,a),u);
    return std::abs(dimension_dot(u,v))>1.-1e-10&&std::hypot(offset.x,offset.y,offset.z)<1e-8;
}
// Used only to retain the established shared-axis angle controls. Different
// authored axes keep independent side settings; exact requests validate again.
inline bool feature_sides_share_rotation_axis(const FeatureParameters& p) {
    if(p.symmetric)return true;
    const auto& a=p.sides[0].rotation_axis;const auto& b=p.sides[1].rotation_axis;
    if(!a&&!b)return true;
    return a&&b&&same_rotation_axis(a->point,a->direction,b->point,b->direction);
}
inline bool feature_requires_sketch_rotation_axis(const FeatureParameters& p) {
    for(unsigned side=0;side<2;++side) {
        const auto value=p.effective_side(side);
        if(value.operation==FeatureSideOperation::Revolution&&!value.rotation_axis)return true;
    }
    return false;
}
}
