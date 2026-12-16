#pragma once
#include "drawing.hpp"
#include <zima/document/gear_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <QDirIterator>
#include <QtMath>
#include <map>

namespace zima::app::dxf {
struct SpurOptions {
    document::gear_geometry::Parameters gear;
    double bore{};
    bool teeth=true,pitch=true,root=false,axes=true;
};

// Store each flank as the very same bounded cubic spans used by Part.
// Fitting is performed once per gear, independent of tooth count and zoom.
inline Block spurBlock(const SpurOptions& options){
    namespace gg=document::gear_geometry;
    const gg::Profile profile(options.gear);
    gg::require(options.bore>=0.&&options.bore<2.*profile.rf,"Bore exceeds the root circle");
    Block block;
    auto& out=block.members;
    auto circle=[&](double radius,QString layer="0"){
        Shape s{Kind::Circle,{{0,0}}};
        s.radius=radius;s.layer=layer;out.append(s);
    };
    if(options.teeth){
        Shape side{Kind::Spline,{}};
        const auto append=[&](const auto& spans){
            for(const auto& span:spans){
                const auto t=double(side.points.size()/3);
                const bool first=side.points.empty();
                for(int i=first?0:1;i<4;++i){
                    side.knots<<t;
                    side.points<<QPointF(span.poles[i].x,span.poles[i].y);
                }
            }
        };
        append(profile.root);append(profile.flank);
        for(int i=0;i<4;++i)side.knots<<double(side.points.size()/3);
        const auto halfGap=[](QPointF p){return qRadiansToDegrees(std::atan2(p.x(),p.y()));};
        const auto floor=halfGap(side.points.first()),tip=halfGap(side.points.last());
        const auto step=360./options.gear.teeth;
        gg::require(floor>=-1.e-9&&tip>0.&&2*tip<step,"Invalid gear tooth spacing");
        for(unsigned i=0;i<options.gear.teeth;++i){
            const auto theta=i*step;
            for(int sign:{1,-1}){
                QTransform transform;transform.rotate(theta);transform.scale(sign,1);
                out.append(side.moved(transform));
            }
            const auto arc=[&](double radius,double start,double span){
                Shape s{Kind::Arc,{{0,0}}};
                s.radius=radius;s.start=std::fmod(start+360.,360.);s.span=span;
                out.append(s);
            };
            if(floor>1.e-10)arc(profile.rf,theta+90.-floor,2*floor);
            arc(profile.ra,theta+90.+tip,step-2*tip);
        }
    }else circle(profile.ra);
    if(options.bore>0.)circle(options.bore*.5);
    if(options.root)circle(profile.rf,"02-THIN");
    if(options.pitch)circle(profile.r,"03-CENTER");
    if(options.axes){
        const auto a=profile.ra+2.*options.gear.module;
        for(QPointF p:{QPointF(a,0),QPointF(0,a)}){
            Shape s{Kind::Line,{-p,p}};s.layer="03-CENTER";out.append(s);
        }
    }
    return block;
}

inline QString sectionName(const QString& path){
    auto name=QFileInfo(path).completeBaseName();
    if(name.endsWith("-L1000"))name.chop(6);
    return name;
}
inline QStringList sectionFiles(const QString& tables){
    QStringList paths;
    if(tables.isEmpty())return paths;
    QDirIterator it(QDir(tables).filePath("15-SEMI-FINISHED"),{"*.prtz"},
                    QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(it.hasNext())paths.append(it.next());
    paths.sort(Qt::CaseInsensitive);
    return paths;
}

// Read only the chosen section. The placed INSERT owns its geometry and has
// no link back to a catalogue Part. Resolve fillets before extracting edges.
inline Block sectionBlock(const QString& file){
    const auto part=document::PartDocument::load(std::filesystem::path(file.toStdU16String()));
    if(part.sketches.size()!=1)throw std::runtime_error("Expected one section sketch");
    const auto sketch=part.sketches.front().evaluated_profile_sketch();
    if(!sketch.ellipses.empty()||!sketch.elliptical_arcs.empty()||!sketch.bsplines.empty()||
       !sketch.import_blocks.empty()||!sketch.curve_trims.empty())throw std::runtime_error("Unsupported section curve");
    std::map<std::string,QPointF> points;
    for(const auto& p:sketch.points)points.emplace(p.id,QPointF(p.x,p.y));
    Block block;
    auto& out=block.members;
    for(const auto& l:sketch.segments)if(!l.construction&&!l.centerline)
        out.append(Shape{Kind::Line,{points.at(l.first_point_id),points.at(l.second_point_id)}});
    for(const auto& c:sketch.circles)if(!c.construction&&!c.centerline){
        Shape s{Kind::Circle,{points.at(c.center_point_id)}};s.radius=c.radius;out.append(s);
    }
    for(const auto& a:sketch.arcs)if(!a.construction&&!a.centerline){
        Shape s{Kind::Arc,{points.at(a.center_point_id)}};
        s.radius=a.radius;s.start=qRadiansToDegrees(a.start_angle);
        s.span=std::fmod(qRadiansToDegrees(a.end_angle-a.start_angle)+360.,360.);
        if(s.span<=0.||length(s.at(0)-points.at(a.start_point_id))>1.e-6||
           length(s.at(1)-points.at(a.end_point_id))>1.e-6)throw std::runtime_error("Invalid section arc");
        out.append(s);
    }
    if(out.empty())throw std::runtime_error("Missing profile geometry");
    return block;
}
}
