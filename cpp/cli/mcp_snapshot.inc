// SPDX-License-Identifier: GPL-3.0-or-later
// Explicit offscreen inspection only. No sample is used for model references.
#include <QBuffer>
#include <QImage>
#include <QPainter>
#include <QVector3D>
namespace zima::cli {
namespace {
using V=QVector3D;
V view_direction(const McpJson& view){
    if(view.is_array()&&view.size()==3){
        V d(view.at(0).get<float>(),view.at(1).get<float>(),view.at(2).get<float>());
        if(d.lengthSquared()>1e-10f&&std::isfinite(d.lengthSquared()))return d.normalized();
    }
    static const std::map<std::string,V> axes={{"ISO",V(1,-1,1).normalized()},{"TOP",{0,0,1}},
        {"FRONT",{0,-1,0}},{"RIGHT",{1,0,0}},{"LEFT",{-1,0,0}},{"BACK",{0,1,0}},{"BOTTOM",{0,0,-1}}};
    if(view.is_string()&&axes.contains(view.get<std::string>()))return axes.at(view.get<std::string>());
    throw std::invalid_argument("invalid_view");
}
McpJson pictures(const workspace::Workspace& ws,const McpJson& q){
    const auto views=q.value("views",McpJson::array({"ISO"}));
    const auto w=q.value("width",480),h=q.value("height",360);
    if(w<64||h<64||w>1600||h>1600||!views.is_array()||views.empty()||views.size()>7||
       w*h*views.size()>4000000)throw std::invalid_argument("snapshot_limit");
    const auto& id=ws.active_document_id();
    const auto owner=q.value("owner",""),path=q.value("instance_path",""),focus=q.value("highlight","");
    auto mesh=ws.authoritative_viewer_mesh(id);
    auto matches=[&](const auto& ref){return (owner.empty()||owner==ref.owner_id)&&(path.empty()||path==ref.instance_path.get());};
    McpJson images=McpJson::array();
    std::size_t encoded=0;
    for(const auto& view:views){
        const auto z=view_direction(view);
        const auto x=V::crossProduct(std::abs(z.z())>0.999f?V(0,1,0):V(0,0,1),z).normalized();
        const auto y=V::crossProduct(x,z);
        auto project=[&](const kernel::Vec3& p){
            const V a(float(p.x),float(p.y),float(p.z));
            return V(V::dotProduct(a,x),V::dotProduct(a,y),V::dotProduct(a,z));
        };
        float x0=1.e30f,x1=-x0,y0=x0,y1=-x0;
        auto fit=[&](V a){
            x0=std::min(x0,a.x());x1=std::max(x1,a.x());y0=std::min(y0,a.y());y1=std::max(y1,a.y());
        };
        auto accept=[&](std::size_t i){
            if(path.empty()&&owner.empty())return true;
            return i<mesh.triangle_references.size()&&matches(mesh.triangle_references[i]);
        };
        for(std::size_t i=0;i+2<mesh.triangles.size();i+=3)if(accept(i/3))
            for(int j=0;j<3;++j)fit(project(mesh.vertices.at(mesh.triangles[i+j])));
        for(const auto& edge:mesh.edges)if(matches(edge.reference)&&!edge.overlay)
            for(auto& p:edge.points)fit(project(p));
        if(x1<x0||!std::isfinite(x1-x0+y1-y0))throw std::invalid_argument("empty_view");
        const auto scale=0.88f*std::min(w/std::max(x1-x0,1.e-6f),h/std::max(y1-y0,1.e-6f));
        auto pixel=[&](const kernel::Vec3& p){
            auto a=project(p);return V((a.x()-(x1+x0)*.5f)*scale+w*.5f,(a.y()-(y1+y0)*.5f)*scale+h*.5f,a.z()*scale);
        };
        QImage img(w,h,QImage::Format_ARGB32);
        img.fill(q.value("transparent",false)?qRgba(0,0,0,0):qRgb(245,248,251));
        std::vector<float> depth(w*h,-std::numeric_limits<float>::infinity());
        const bool wire=q.value("wire",false);
        if(!wire)for(std::size_t i=0;i+2<mesh.triangles.size();i+=3){
            if(!accept(i/3))continue;
            const auto a=pixel(mesh.vertices.at(mesh.triangles[i])),b=pixel(mesh.vertices.at(mesh.triangles[i+1])),c=pixel(mesh.vertices.at(mesh.triangles[i+2]));
            const auto u=b-a,v=c-a,n=V::crossProduct(u,v);
            if(std::abs(n.z())<1.e-7f)continue;
            const int shade=105+int(110*std::abs(V::dotProduct(n.normalized(),V(-.35f,-.5f,.79f).normalized())));
            const auto color=qRgb(shade-18,shade,shade+18);
            const auto hi=std::min(w-1,int(std::max({a.x(),b.x(),c.x()})));
            const auto bottom=std::min(h-1,int(std::max({a.y(),b.y(),c.y()})));
            for(int r=std::max(0,int(std::min({a.y(),b.y(),c.y()})));r<=bottom;++r)
                for(int col=std::max(0,int(std::min({a.x(),b.x(),c.x()})));col<=hi;++col){
                    float dx=col+.5f-a.x(),dy=r+.5f-a.y();
                    float s=(dx*v.y()-dy*v.x())/n.z(),t=(dy*u.x()-dx*u.y())/n.z();
                    if(s<0||t<0||s+t>1)continue;
                    float d=a.z()+s*u.z()+t*v.z();
                    if(d>depth[r*w+col]){depth[r*w+col]=d;img.setPixel(col,r,color);}
                }
        }
        for(const auto& edge:mesh.edges)if(matches(edge.reference)&&!edge.overlay&&!edge.parameter_seam){
            bool mark=!focus.empty()&&edge.reference.owner_id==focus;
            for(std::size_t i=1;i<edge.points.size();++i){
                auto a=pixel(edge.points[i-1]),b=pixel(edge.points[i]);
                const int num=std::max(1,int(std::ceil((b-a).toVector2D().length()*1.5f)));
                for(int k=0;k<=num;++k){
                    auto p=a+(b-a)*(float(k)/num);
                    int col=int(p.x()),row=int(p.y());
                    if(row>=0&&col>=0&&row<h&&col<w&&(wire||mark||p.z()>=depth[row*w+col]-1.5f))
                        img.setPixel(col,row,mark?qRgb(0,166,205):qRgb(30,48,62));
                }
            }
        }
        QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
        if(!img.save(&buffer,"PNG"))throw std::invalid_argument("png_failure");
        encoded+=bytes.size();
        if(encoded>3*1024*1024)throw std::invalid_argument("snapshot_limit");
        images.push_back({{"type","image"},{"mimeType","image/png"},{"data",bytes.toBase64().toStdString()}});
    }
    return {{"images",images},{"width",w},{"height",h},{"views",views}};
}
}
}
