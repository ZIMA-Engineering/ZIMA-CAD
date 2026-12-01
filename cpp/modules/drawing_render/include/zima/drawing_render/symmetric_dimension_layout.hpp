#pragma once
#include <zima/viewer/dimension_presentation.hpp>

namespace zima::drawing_render {
// The evaluator has already certified the actual pair of exact supports.
// Clip only presentation strokes, in paper units, beyond their symmetry axis.
// The measured value and persisted attachments are never halved or reflected.
template<class Project>
void shorten_symmetric_dimension(viewer::DimensionPresentation& layout,
                                 const kernel::ViewerDimension& source,
                                 Project project,double paper_scale) {
    if(!layout.valid)return;
    const auto first=project(source.line_first),second=project(source.line_second);
    auto origin=(first+second)*.5;
    if(source.kind==kernel::ViewerDimensionKind::Angular)origin=project(source.witness_first);
    const auto normal=viewer::dimension_screen_unit(second-first);
    const auto distance=[&](QPointF p){return viewer::dimension_screen_dot(p-origin,normal)-3*paper_scale;};
    std::vector<QPolygonF> clipped;
    for(std::size_t k=0;k<layout.curves.size();++k) {
        // The second witness belongs to the omitted side of the full dimension.
        if(k==1){clipped.emplace_back();continue;}
        const auto& curve=layout.curves[k];QPolygonF part;
        for(qsizetype i=1;i<curve.size();++i) {
            auto a=curve[i-1],b=curve[i];const double da=distance(a),db=distance(b);
            if(da>0&&db>0){if(part.size()>1)clipped.push_back(part);part.clear();continue;}
            if(da>0)a+=(b-a)*(da/(da-db));
            if(db>0)b+=(a-b)*(db/(db-distance(a)));
            if(part.empty())part<<a;
            part<<b;
            if(db>0){clipped.push_back(part);part.clear();}
        }
        if(part.size()>1)clipped.push_back(part);
    }
    layout.curves=std::move(clipped);
    if(layout.arrows.size()>1)layout.arrows.resize(1);
}
}
