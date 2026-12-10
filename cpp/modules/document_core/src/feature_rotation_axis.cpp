#include <zima/document/feature_rotation_axis.hpp>
#include <zima/sketcher/curve_axis.hpp>

namespace zima::document {
std::optional<kernel::ViewerAxis> feature_rotation_axis_source(const ConstructionReference& ref,
        const kernel::ViewerReferenceGeometry& geometry,double tolerance) {
    using namespace kernel;
    if(ref.external_source&&!ref.external_source->available)return {};
    const auto matches=[&](const auto& candidate) {
        return candidate.owner_id==ref.owner_id&&candidate.semantic_key==ref.semantic_key&&candidate.instance_path==ref.instance_path;
    };
    const auto axis=std::ranges::find_if(geometry.axes,[&](const auto& a){return matches(a.reference);});
    std::optional<ViewerAxis> result;
    if(axis!=geometry.axes.end())result=*axis;
    else {
        const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e){return matches(e.reference);});
        if(edge!=geometry.edges.end()&&edge->exact_spline) {
            if(const auto exact=sketcher::certified_curve_axis(*edge->exact_spline,tolerance))
                result=ViewerAxis{exact->point,exact->direction};
        } else {
            const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& f){return matches(f)&&f.surface;});
            if(face!=geometry.triangle_references.end()&&face->surface->kind==SurfaceGeometry::Kind::Cylinder)
                result=ViewerAxis{face->surface->origin,face->surface->axis};
        }
    }
    if(!result)return {};
    result->direction=dimension_unit(result->direction);
    if(dimension_dot(result->direction,result->direction)<.5)return {};
    if(ref.flip)result->direction=dimension_scale(result->direction,-1);
    result->reference={ref.owner_id,ref.semantic_key,ref.instance_path};return result;
}
}
