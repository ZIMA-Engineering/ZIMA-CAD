#pragma once
#include <algorithm>
#include <cmath>
#include <zima/assembly/assembly_document.hpp>

namespace zima::app {
inline bool bounded_translation_row(const assembly::ComponentPlacementReference& row) {
    return row.mate_type==assembly::MateKind::PlaneCoincident&&!row.offset_locked&&
        (row.lower_limit||row.upper_limit);
}
inline std::vector<std::pair<kernel::Vec3,kernel::Vec3>> component_translation_guides(
        const assembly::AssemblyDocument& document,const assembly::PartOccurrence& occurrence) {
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> guides;
    const kernel::Vec3 origin{occurrence.placement.x,occurrence.placement.y,occurrence.placement.z};
    for(std::size_t index=0;index<occurrence.placement_references.size();++index) {
        const auto& row=occurrence.placement_references[index];if(!bounded_translation_row(row))continue;
        const auto target=document.resolve_plane(row.target_reference);if(target.status!=assembly::MateStatus::Valid)continue;
        auto released=document;auto* component=released.find_occurrence(occurrence.occurrence_id);
        component->placement_references.erase(component->placement_references.begin()+index);
        const auto n=target.plane.normal;const double length=std::hypot(n.x,n.y,n.z);if(length<=1e-12)continue;
        const kernel::Vec3 normal{n.x/length,n.y/length,n.z/length};
        // Release only this distance. Other mates and coordinate locks still
        // define the exact pure-translation direction, including oblique axes.
        const auto axis=released.component_drag_translation(occurrence.occurrence_id,normal);
        const double change=axis.x*normal.x+axis.y*normal.y+axis.z*normal.z;if(change<=1e-12)continue;
        const auto point=[&](double value){const double amount=(value-row.offset)/change;return kernel::Vec3{origin.x+axis.x*amount,origin.y+axis.y*amount,origin.z+axis.z*amount};};
        guides.emplace_back(point(row.lower_limit.value_or(row.offset-30)),point(row.upper_limit.value_or(row.offset+30)));
    }
    return guides;
}
inline bool component_translation_control(const assembly::PartOccurrence& occurrence,
        const assembly::ComponentConstraintState& state,
        const assembly::AssemblyDocument* placement_document = nullptr) {
    if(occurrence.grounded||occurrence.suppressed||occurrence.source_missing||occurrence.derived_copy||
            !occurrence.placement_valid)return false;
    if(std::ranges::any_of(occurrence.placement_references,bounded_translation_row))return true;
    if(!state.coordinate_free[0]&&!state.coordinate_free[1]&&!state.coordinate_free[2])return false;
    if(!placement_document)return occurrence.placement_references.empty();
    // Test the same pure-translation projection used by dragging. A free
    // rotation about an offset axis can move the origin, but is not a slider.
    // Numeric coordinate locks are also respected by this existing projector.
    for(const kernel::Vec3 axis: {kernel::Vec3{1,0,0},kernel::Vec3{0,1,0},kernel::Vec3{0,0,1}}) {
        const auto free=placement_document->component_drag_translation(occurrence.occurrence_id,axis);
        if(std::hypot(free.x,free.y,free.z)>1e-7)return true;
    }
    return false;
}
}
