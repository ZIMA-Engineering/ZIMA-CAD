#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <algorithm>

namespace zima::assembly {
// Persisting a structurally valid definition is independent of preparing its
// motion equations. Authoring may start with one anchor and add joints later.
inline bool mechanism_has_motion_inputs(const PlanarMechanismDefinition& definition) {
    return definition.components.size() >= 2 &&
        std::ranges::any_of(definition.components, [](const auto& member) { return member.grounded; }) &&
        std::ranges::any_of(definition.joints, [](const auto& joint) {
            return joint.kind != MechanismJointKind::Fixed;
        });
}
}
