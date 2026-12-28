#pragma once
#include <zima/assembly/weld_support.hpp>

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
            reused=prior!=previous->welds.end()&&((weld.interface_only&&prior->interface_only&&
                 (!weld.definition.is_seam()||weld.seam_patch==prior->seam_patch))||
                (weld.spots&&weld.spots==prior->spots)||
                (weld.solid&&prior->solid&&prior->solid->shares_with(*weld.solid)));
        }
        if(weld.definition.is_seam()) {
            const auto& id=weld.definition.seam_sketch;
            const auto sketch=std::ranges::find(doc.sketches,id,&sketcher::Sketch::id);
            const auto* owner=sketch==doc.sketches.end()?nullptr:doc.find_sketch_container(sketch->owner_container_id);
            if(!owner||owner->suppressed||!owner->placement.reference_valid||!doc.history_visible(owner->id)) {
                weld.invalidate();continue;
            }
            if(reused) {
                const auto old=std::ranges::find(previous->sketches,id,&sketcher::Sketch::id);
                const auto prior=std::ranges::find(previous->welds,weld.id,&Weld::id);
                if(old==previous->sketches.end()||prior->definition!=weld.definition||old->serialized()!=sketch->serialized()) {
                    weld.invalidate();continue;
                }
            }
        }
        const auto& d=weld.definition;
        for(const auto* dependency:std::array<const WeldFace*,4>{&d.faces[0],&d.faces[1],d.end_faces[0]?&*d.end_faces[0]:nullptr,
                                  d.end_faces[1]?&*d.end_faces[1]:nullptr}) {
            if(!dependency)continue;
            const auto& ref=*dependency;
            const auto* part=doc.find_occurrence(ref.occurrence);
            if(!part||part->source_missing||!part->placement_valid||!weld_support_current(*part,ref)||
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
