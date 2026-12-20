#pragma once

#include <zima/kernel/geometry_kernel.hpp>
#include <QMatrix4x4>
#include <QPointF>
#include <algorithm>
#include <map>
#include <cmath>

namespace zima::viewer {

// Only FEM pictograms use this layout. A region boundary, dimension or
// measured distance must remain at its actual model coordinates.
inline bool fem_symbol(const kernel::ViewerEdge& edge) {
    return edge.annotation && edge.annotation->arrow_length>0. &&
        edge.reference.semantic_key.starts_with("fem:mark:");
}

// Project the attachment normally, then draw the oriented diagram in logical
// pixels at that depth. Camera rotation preserves directional foreshortening.
// No change of zoom, perspective depth or device pixel ratio enters its size.
class FemSymbolLayout {
    QMatrix4x4 view_;
    std::map<kernel::ObjectEnvelopeKey,const kernel::AnnotationStroke*> labels_;
public:
    static constexpr double length=44.;
    explicit FemSymbolLayout(const QMatrix4x4& view):view_(view){}
    void record(const kernel::ViewerEdge& edge){
        if(fem_symbol(edge))
            labels_[{edge.reference.owner_id,edge.reference.instance_path}]=&*edge.annotation;
    }
    template<class Project>
    QPointF point(const kernel::AnnotationStroke& symbol,kernel::Vec3 p,const Project& project,
                  bool label_offset=false)const {
        const auto a=label_offset?symbol.grip:symbol.contact;
        const double k=length/symbol.arrow_length;
        const auto d=view_.mapVector(QVector3D((p.x-a.x)*k,(p.y-a.y)*k,(p.z-a.z)*k));
        return project(a)+QPointF(d.x(),-d.y());
    }
    template<class Project>
    QPointF label(const kernel::ViewerConstraintMarker& marker,const Project& project)const {
        if(marker.reference.semantic_key=="fem:label"){
            const auto it=labels_.find({marker.reference.owner_id,marker.reference.instance_path});
            if(it!=labels_.end())return point(*it->second,marker.position,project,true);
        }
        return project(marker.position);
    }
    template<class Project>
    double distance(const kernel::ViewerEdge& edge,QPointF cursor,const Project& project)const{
        double best=1.e30;
        if(edge.points.empty())return best;
        auto a=point(*edge.annotation,edge.points.front(),project);
        for(std::size_t i=1;i<edge.points.size();++i){
            const auto b=point(*edge.annotation,edge.points[i],project);
            const auto d=b-a;
            const double n=QPointF::dotProduct(d,d);
            const double t=n>0?std::clamp(QPointF::dotProduct(cursor-a,d)/n,0.,1.):0.;
            const auto error=cursor-(a+d*t);
            best=std::min(best,QPointF::dotProduct(error,error));
            a=b;
        }
        return std::sqrt(best);
    }
};
} // namespace zima::viewer
