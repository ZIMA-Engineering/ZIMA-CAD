#pragma once
#include <algorithm>
#include <cmath>
#include <zima/assembly/assembly_document.hpp>

namespace zima::app {
inline bool bounded_translation_row(const assembly::ComponentPlacementReference& row) {
    return row.mate_type==assembly::MateKind::PlaneCoincident&&!row.offset_locked&&
        (row.lower_limit||row.upper_limit);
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
