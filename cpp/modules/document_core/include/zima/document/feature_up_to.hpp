#pragma once
#include <zima/document/feature_parameters.hpp>
#include <zima/document/profile_targets.hpp>
#include <algorithm>
#include <cmath>

namespace zima::document {
inline bool feature_uses_extended_up_to(const FeatureParameters& parameters) {
    if(parameters.type!=FeatureType::Modeling)return false;
    for(std::size_t side=0;side<(parameters.symmetric?1u:2u);++side) {
        const auto& value=parameters.effective_side(side);
        if(value.operation==FeatureSideOperation::Extrusion&&value.extrusion_extent==EndCondition::UpTo&&
                (value.targets.size()>1||value.up_to.length_correction!=0||
                    (parameters.result_type==ProfileResultType::Solid&&value.up_to.from_target_surface)||
                    std::ranges::any_of(value.targets,[](const auto& t){return t.external_source.has_value();})))return true;
        if(value.operation==FeatureSideOperation::Revolution&&value.rotation_extent==FeatureRotationExtent::UpTo&&
                (value.targets.size()>1||value.up_to.angle_correction_degrees!=0))return true;
    }
    return false;
}
// These limits require the command-local native calculation. The analytical
// preview must never substitute an untrimmed nominal operation for them.
inline bool feature_side_requires_exact_preview(const FeatureSideParameters& value) {
    // A curved support may extend beyond the selected face's display triangles
    // (for example either half of a symmetric cylinder). Only the native tool
    // wire follows the same exact supporting surface as the accepted operation.
    return (value.operation==FeatureSideOperation::Extrusion&&value.extrusion_extent==EndCondition::UpTo&&
            (value.targets.size()>1||std::ranges::any_of(value.targets,[](const auto& target){return target.kind==EndTargetKind::Face;})))||
        (value.operation==FeatureSideOperation::Revolution&&value.rotation_extent==FeatureRotationExtent::UpTo&&
            (value.targets.size()>1||value.up_to.angle_correction_degrees!=0));
}
inline bool feature_up_to_requires_exact_preview(const FeatureParameters& parameters,
        std::optional<kernel::Vec3> profile_normal=std::nullopt) {
    if(parameters.type!=FeatureType::Modeling)return false;
    const auto& a=parameters.sides[0];
    const auto& b=parameters.sides[parameters.symmetric?0:1];
    if(feature_side_requires_exact_preview(a)||(!parameters.symmetric&&feature_side_requires_exact_preview(b)))return true;
    if(parameters.result_type==ProfileResultType::Surface||a.operation!=b.operation||
            a.targets.size()!=1||b.targets.size()!=1)return false;
    const bool linear=a.operation==FeatureSideOperation::Extrusion&&
        a.extrusion_extent==EndCondition::UpTo&&b.extrusion_extent==EndCondition::UpTo;
    const bool angular=a.operation==FeatureSideOperation::Revolution&&
        a.rotation_extent==FeatureRotationExtent::UpTo&&b.rotation_extent==FeatureRotationExtent::UpTo;
    if(!linear&&!angular)return false;
    // Opposed inclined cuts may discard part of the section. Independent
    // analytical branches are sufficient for ordinary parallel end planes.
    for(const auto* branch:{&a,&b}){
        const auto& target=branch->targets.front();
        if(target.kind!=EndTargetKind::Plane)continue;
        // A live datum can have moved since its last fallback was captured.
        if(angular||profile_target_is_datum(target.reference)||
                parameters.profile_source==ProfileSource::External)return true;
        const auto n=target.fallback_normal;
        const auto axis=profile_normal.value_or(a.targets.front().fallback_normal);
        const auto dot=n.x*axis.x+n.y*axis.y+n.z*axis.z;
        if(!std::isfinite(dot)||std::abs(dot)<1.e-12||
           std::hypot(n.y*axis.z-n.z*axis.y,n.z*axis.x-n.x*axis.z,n.x*axis.y-n.y*axis.x)>1.e-10*std::abs(dot))return true;
    }
    return false;
}
} // namespace zima::document
