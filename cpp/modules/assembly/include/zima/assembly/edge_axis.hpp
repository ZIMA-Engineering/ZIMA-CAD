#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <cmath>
#include <tuple>

namespace zima::assembly {
// A linear mate uses the authored segment as an unbounded line. A display
// chord of a curved reference must never become an assembly axis.
[[nodiscard]] inline std::optional<ResolvedAxis> edge_axis(const kernel::ViewerEdge& edge) {
    if(!edge.reference.valid()||edge.parameter_seam||edge.annotation)return {};
    const auto& curve=edge.exact_spline;
    if(curve&&curve->degree!=1)return {};
    const auto& ends=curve?curve->poles:edge.points;
    if(ends.size()!=2)return {};
    auto a=ends.front(),b=ends.back();
    const double length=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
    if(!std::isfinite(length)||length<=1.e-9)return {};
    if(edge.measured_length&&std::abs(length-*edge.measured_length)>1.e-7+1.e-10*length)return {};
    // Stable vertex order keeps Flip independent of kernel traversal order.
    const auto& ids=edge.edge_treatment_endpoint_references;
    if(ids.size()==2&&ids[0].valid()&&ids[1].valid()&&!edge.points.empty()){
        const auto& p=edge.points.front();
        const bool reversed=std::hypot(a.x-p.x,a.y-p.y,a.z-p.z)>std::hypot(b.x-p.x,b.y-p.y,b.z-p.z);
        if(reversed!=(std::tie(ids[1].owner_id,ids[1].semantic_key)<std::tie(ids[0].owner_id,ids[0].semantic_key)))
            std::swap(a,b);
    }
    return ResolvedAxis{a,{(b.x-a.x)/length,(b.y-a.y)/length,(b.z-a.z)/length}};
}
} // namespace zima::assembly
