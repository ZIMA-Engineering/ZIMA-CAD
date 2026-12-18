#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <QMatrix4x4>
#include <QPolygonF>
#include <algorithm>
#include <ranges>

namespace zima::viewer {
// Render helpers are screen-sized symbols attached to an authored world point.
// Only their presentation and hit testing use these coordinates; native model
// references and the camera/light placement remain unchanged.
inline QPolygonF render_marker_polygon(const kernel::ViewerMesh& mesh,
        const kernel::ViewerEdge& edge,const QMatrix4x4& view,const QMatrix4x4& projection,
        int width,int height) {
    const auto anchor=std::ranges::find_if(mesh.constraint_markers,[&](const auto& marker) {
        return marker.reference.semantic_key=="render:label"&&
            marker.reference.owner_id==edge.reference.owner_id&&
            marker.reference.instance_path==edge.reference.instance_path;
    });
    if(anchor==mesh.constraint_markers.end()||width<=0||height<=0)return {};
    const auto p=anchor->position;
    auto clip=projection*view*QVector4D(p.x,p.y,p.z,1);
    if(clip.w()<=1.e-9F)return {};
    clip/=clip.w();
    const QPointF center((clip.x()+1)*width/2.,(1-clip.y())*height/2.);
    QPolygonF result;result.reserve(static_cast<int>(edge.points.size()));
    for(const auto point:edge.points) {
        const auto delta=view.mapVector(QVector3D(point.x-p.x,point.y-p.y,point.z-p.z));
        // The 12-unit direction wire spans 60 logical pixels in side view.
        constexpr double pixels_per_unit=5.;
        result<<center+QPointF(pixels_per_unit*delta.x(),-pixels_per_unit*delta.y());
    }
    return result;
}
inline bool render_marker_hit(const QPolygonF& path,QPointF position,double radius=9.) {
    for(int i=1;i<path.size();++i) {
        const auto a=path[i-1],d=path[i]-a,w=position-a;
        const double length=d.x()*d.x()+d.y()*d.y();
        const auto t=length>1.e-12?std::clamp((w.x()*d.x()+w.y()*d.y())/length,0.,1.):0.;
        const auto e=w-t*d;
        if(e.x()*e.x()+e.y()*e.y()<=radius*radius)return true;
    }
    return false;
}
}
