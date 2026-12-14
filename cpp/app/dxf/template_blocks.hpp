#pragma once
#include "drawing.hpp"
#include <zima/workspace/drawing_operations.hpp>
#include <zima/sketcher/svg_geometry.hpp>
#include <QCryptographicHash>
#include <QDir>

namespace zima::app::dxf {
// Conversion is confined to the DXF boundary. Frame and title share the
// native lower-right paper origin. Keep the labels readable in positive X.
struct TemplateBlock {
    Block geometry;
    QMap<int,QString> fields;

    Block filled(const QMap<QString,QString>& values) const {
        auto result=geometry;
        for(auto it=fields.cend();it!=fields.cbegin();){
            --it;
            auto& text=result.members[it.key()];
            text.name=values.value(it.value()).trimmed();
            if(text.name.isEmpty())result.members.removeAt(it.key());
        }
        return result;
    }
};

inline void appendLogo(Block& block,sketcher::TemplateImage image){
    // The factory Illustrator SVG uses four paint-only CSS classes. For an
    // outline export remove just those styles from this exact artwork. Leave
    // all path data, image placement and the shared SVG importer untouched.
    auto data=QByteArray::fromBase64(QByteArray::fromStdString(image.data_base64));
    if(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex()==
       "49720e4587b70c2d7f069807b269567ede998a2c7d8b56d601028c29f3893894"){
        const auto first=data.indexOf("<style");
        data.remove(first,data.indexOf("</style>")+8-first);
        data.replace("style=\"enable-background:new 157.2 336.6 254.7 47.4;\"","");
        for(int i=0;i<4;++i)data.replace("class=\"st"+QByteArray::number(i)+"\"","");
        image.data_base64=data.toBase64().toStdString();
    }
    for(const auto& fill:sketcher::exact_svg_fills(image)){
        for(const auto& curve:fill.boundaries){
            Shape s{Kind::Spline};
            s.degree=curve.degree;
            for(const auto& p:curve.poles)s.points.append(QPointF(-p.x,p.y));
            for(auto k:curve.knots)s.knots.append(k);
            for(auto w:curve.weights)s.weights.append(w);
            block.members.append(std::move(s));
        }
    }
}

inline TemplateBlock convertTemplate(const QString& path,const QString& variant,bool title){
    auto document=drawing::DrawingDocument::create_default();
    auto& sheet=document.sheets.front();
    workspace::load_drawing_template(document,sheet.id,std::filesystem::path(path.toStdU16String()),
        title,nullptr,{},variant.toStdString());
    TemplateBlock result;
    auto& shapes=result.geometry.members;
    auto point=[](drawing::Point2 p){return QPointF(-p.x,p.y);};
    drawing::TemplateLayout layout;
    QMap<QString,QString> markers;
    if(title){
        // Resolve symbol geometry and label alignment exactly as in Drawings.
        // Substitute user values only after expansion so e.g. '&' stays literal.
        for(auto& f:sheet.title_block_fields){
            if(!f.expression.starts_with('&'))continue;
            auto marker=QStringLiteral("ZC_FIELD_%1").arg(markers.size());
            markers.insert(marker,QString::fromStdString(f.expression));
            f.expression=f.value=marker.toStdString();
        }
        layout=drawing::title_block_layout(sheet,{});
        for(const auto& image:layout.images)if(image.visible)appendLogo(result.geometry,image);
    }else{
        layout.lines=std::move(sheet.frame_lines);
        layout.circles=std::move(sheet.frame_circles);
        layout.texts=std::move(sheet.frame_texts);
        if(sheet.frame_trimming_marks){
            for(double x:{0.,-sheet.width_mm()})for(double y:{0.,sheet.height_mm()}){
                const double dx=x==0?-1:1,dy=y==0?1:-1;
                Shape mark{Kind::Polyline,{{x,y},{x+10*dx,y},{x+10*dx,y+5*dy},
                    {x+5*dx,y+5*dy},{x+5*dx,y+10*dy},{x,y+10*dy}}};
                mark.closed=true;shapes.append(mark);
            }
        }
    }
    // Layer 0 inherits FRAME or TITLE from INSERT. Use dedicated layers for
    // the other native pens and for the repeated part-list row.
    const auto memberLayer=[&](drawing::DrawingPen pen,drawing::Point2 a,drawing::Point2 b)->QString{
        using Pen=drawing::DrawingPen;
        if(title)for(const auto& r:sheet.repeat_regions){
            const auto inside=[&](drawing::Point2 p){
                return p.x>=r.x-1.e-6&&p.x<=r.x+r.width+1.e-6&&p.y>=r.y-1.e-6&&p.y<=r.y+r.height+1.e-6;
            };
            if(inside(a)&&inside(b))return "BOM";
        }
        if(pen==Pen::Yellow)return "TEXT";
        if(pen==Pen::Red)return "HEAVY";
        if(pen==Pen::White&&title)return "THICK";
        if(pen==Pen::Green&&!title)return "THIN";
        return "0";
    };
    for(const auto& l:layout.lines){
        if(length(point(l.first)-point(l.second))>1.e-10)
            shapes.append(Shape{Kind::Line,{point(l.first),point(l.second)},
                l.centerline?QString("CENTER"):memberLayer(l.pen,l.first,l.second)});
    }
    for(const auto& c:layout.circles){
        Shape circle{Kind::Circle,{point(c.center)}};circle.layer=memberLayer(c.pen,c.center,c.center);circle.radius=c.radius;shapes.append(circle);
    }
    for(const auto& t:layout.texts){
        auto label=QString::fromStdString(t.text);
        if(label.isEmpty())continue;
        Shape s{Kind::Text,{point(t.position)}};
        s.layer=memberLayer(t.pen,t.position,t.position);
        s.radius=t.height;s.start=-t.angle;
        s.textX=t.alignment=="center"?1:t.alignment=="right"?2:0;
        s.textY=t.vertical_alignment=="top"?3:t.vertical_alignment=="middle"||t.vertical_alignment=="center"?2:1;
        if(markers.contains(label))result.fields.insert(int(shapes.size()),markers[label]);
        s.name=label.simplified();shapes.append(s);
    }
    if(shapes.isEmpty())throw std::runtime_error("Empty DXF template");
    return result;
}
}
