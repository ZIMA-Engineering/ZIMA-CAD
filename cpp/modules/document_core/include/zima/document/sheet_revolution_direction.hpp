#pragma once
#include <zima/document/part_document.hpp>
#include <algorithm>
#include <cmath>

namespace zima::document {
// Sign of (axis x radius) along the attached section normal, before
// applying the user's direction switch. Work only in authored Sketch XY.
[[nodiscard]] inline int attached_revolution_side(const HistoryContainer& owner,
        const sketcher::Sketch& sketch) {
    if(owner.feature_kind!=FeatureKind::Revolution||!owner.revolution.sheet_metal||
       !owner.revolution.sheet_attachment||owner.revolution.sketch_id!=sketch.id)return 0;
    const auto axis=std::ranges::find(sketch.segments,owner.revolution.axis_segment_id,&sketcher::SketchSegment::id);
    const auto profile=std::ranges::find_if(sketch.segments,[](const auto& s){return !s.construction;});
    if(axis==sketch.segments.end()||!axis->centerline||profile==sketch.segments.end())return 0;
    const auto* a=sketch.find_point(axis->first_point_id);
    const auto* b=sketch.find_point(axis->second_point_id);
    if(!a||!b)return 0;
    const double dx=b->x-a->x,dy=b->y-a->y,length=std::hypot(dx,dy);
    if(length<.001)return 0;
    int side=0;
    for(const auto* id:{&profile->first_point_id,&profile->second_point_id}) {
        const auto* point=sketch.find_point(*id);
        if(!point)return 0;
        const double distance=(dx*(point->y-a->y)-dy*(point->x-a->x))/length;
        if(!std::isfinite(distance)||std::abs(distance)<1e-7||side*distance<0)return 0;
        side=distance>0?1:-1;
    }
    return side;
}

// Only compensate an edit that crosses the generator. Opening a document
// and explicitly switching direction keep the original angular convention.
inline bool preserve_attached_revolution_direction(HistoryContainer& owner,int before,
        const sketcher::Sketch& edited) {
    if(!before||attached_revolution_side(owner,edited)!=-before)return false;
    auto& direction=owner.revolution.direction;
    direction=direction==ExtrusionDirection::Forward?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
    return true;
}
}
