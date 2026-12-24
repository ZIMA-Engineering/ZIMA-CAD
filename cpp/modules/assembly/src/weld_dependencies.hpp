#pragma once
#include <zima/assembly/assembly_document.hpp>

namespace zima::assembly::detail {
// Direct edits can invalidate an input before the next explicit Regenerate.
// Retain the definition and last frame, never a detached solid or its mass.
inline void invalidate_detached_welds(AssemblyDocument& doc,const AssemblyDocument* previous=nullptr) {
    if(doc.welds.empty())return;
    const auto suppressed=doc.effectively_suppressed_occurrences();
    for(auto& weld:doc.welds) {
        if(weld.suppressed||!weld.calculated())continue;
        bool reused=false;
        if(previous) {
            const auto prior=std::ranges::find(previous->welds,weld.id,&Weld::id);
            reused=prior!=previous->welds.end()&&((weld.interface_only&&prior->interface_only)||
                (weld.spots&&weld.spots==prior->spots)||
                (weld.solid&&prior->solid&&prior->solid->shares_with(*weld.solid)));
        }
        for(const auto& ref:weld.definition.faces) {
            const auto* part=doc.find_occurrence(ref.occurrence);
            if(!part||part->source_missing||!part->placement_valid||part->source_document_id!=ref.document||
               suppressed.contains(ref.occurrence)) {
                weld.invalidate();break;
            }
            if(!reused)continue;
            const auto* old=previous->find_occurrence(ref.occurrence);
            if(!old||part->placement!=old->placement||
               (!part->calculated_source.shares_with(old->calculated_source)&&
                part->calculated_source.scene_independent_data().kernel_shape!=
                old->calculated_source.scene_independent_data().kernel_shape)) {
                weld.invalidate();break;
            }
        }
    }
}
}
