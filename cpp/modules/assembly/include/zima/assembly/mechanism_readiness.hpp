#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <algorithm>

namespace zima::assembly {
// Persisting a structurally valid definition is independent of preparing its
// motion equations. Authoring may start with one anchor and add joints later.
inline bool mechanism_has_motion_inputs(const PlanarMechanismDefinition& definition) {
    // Spatial joints may be anchored directly to the owning Assembly's exact
    // datum geometry. The prepared solver already represents that as ground;
    // do not require an additional fixed component just to pass readiness.
    const bool assembly_ground=definition.kinematics==MechanismKinematics::Spatial&&
        std::ranges::any_of(definition.joints,[](const auto& joint) {
            return joint.references&&
                (joint.references->first.instance_path.occurrence_ids.empty()||
                 joint.references->second.instance_path.occurrence_ids.empty());
        });
    return definition.components.size() >= 2 &&
        (assembly_ground||std::ranges::any_of(definition.components, [](const auto& member) { return member.grounded; })) &&
        std::ranges::any_of(definition.joints, [](const auto& joint) {
            return joint.kind != MechanismJointKind::Fixed;
        });
}
}
