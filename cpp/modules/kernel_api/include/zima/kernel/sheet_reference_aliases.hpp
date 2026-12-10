#pragma once
#include <zima/kernel/sheet_attachment_reference.hpp>

namespace zima::kernel {

// A joined native vertex can be published under another branch's identity.
// Retain the authored endpoint aliases only for the same straight sheet edge
// with BOTH ends unchanged. A missing or shortened edge cannot recover its
// points from creation geometry. Used by full and compact boundary packets.
inline void retain_sheet_endpoint_aliases(ViewerEdge& edge,
        std::vector<ViewerPoint>& points,const ViewerReferenceGeometry& authored) {
    if(!sheet_edge_midpoint(edge))return;
    const auto near=[](Vec3 a,Vec3 b) {
        return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=1e-7;
    };
    for(const auto& source:authored.edges) {
        if(source.reference!=edge.reference||!sheet_edge_midpoint(source))continue;
        const bool forward=near(edge.points.front(),source.points.front())&&
            near(edge.points.back(),source.points.back());
        const bool reverse=near(edge.points.front(),source.points.back())&&
            near(edge.points.back(),source.points.front());
        if(!forward&&!reverse)continue;
        for(std::size_t end=0;end<2;++end) {
            const auto index=forward?end:1-end;
            const auto& alias=source.edge_treatment_endpoint_references[index];
            const auto point=std::ranges::find(authored.points,alias,&ViewerPoint::reference);
            const auto position=index==0?source.points.front():source.points.back();
            if(point==authored.points.end()||!near(point->position,position))continue;
            edge.edge_treatment_endpoint_references[end]=alias;
            // Use one authored coordinate in the edge and point cache, avoiding
            // alternating Boolean roundoff during Sketch reference refresh.
            (end==0?edge.points.front():edge.points.back())=point->position;
            const auto existing=std::ranges::find(points,alias,&ViewerPoint::reference);
            if(existing==points.end())points.push_back(*point);
            else existing->position=point->position;
        }
        return;
    }
}
}
