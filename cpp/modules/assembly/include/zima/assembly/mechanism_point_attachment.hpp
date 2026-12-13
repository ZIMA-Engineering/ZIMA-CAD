#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <algorithm>

namespace zima::assembly {
// A grip keeps the native Point's one identity and placement definition. Infer
// its moving member from exactly the same references in the Tree and motion.
// Keep unresolved/suppressed Points discoverable in the Tree for repair; the
// motion controller separately requires valid, unsuppressed geometry.
inline std::optional<std::string> mechanism_point_occurrence(
    const document::ConstructionObject& point) {
    if(point.kind!=document::ConstructionKind::Point||point.references.empty())return {};
    std::optional<std::string> occurrence;
    for(const auto& ref:point.references) {
        const auto path=assembly::InstancePath::decode(ref.instance_path);
        if(path.occurrence_ids.empty())return {};
        const auto& id=path.occurrence_ids.front();
        if(occurrence&&*occurrence!=id)return {};
        occurrence=id;
    }
    return occurrence;
}
inline bool mechanism_contains_point(const assembly::PlanarMechanismDefinition& mechanism,
                                    const document::ConstructionObject& point) {
    if(mechanism.kinematics!=assembly::MechanismKinematics::Spatial)return false;
    const auto occurrence=mechanism_point_occurrence(point);
    return occurrence&&std::ranges::any_of(mechanism.components,[&](const auto& member){
        return member.occurrence_id==*occurrence&&!member.grounded;
    });
}
}
