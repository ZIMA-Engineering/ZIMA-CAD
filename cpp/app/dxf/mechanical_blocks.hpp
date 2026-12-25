#pragma once
#include "drawing.hpp"
#include <zima/document/gear_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/keyway_catalog.hpp>
#include <zima/document/spline_catalog.hpp>
#include <zima/document/sprocket_geometry.hpp>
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
    else if(name.endsWith("-L200"))name.chop(5);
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

inline Block sectionGeometry(const sketcher::Sketch& sketch){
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

// Read only the chosen section. The placed INSERT owns its geometry and has
// no link back to a catalogue Part. Resolve fillets before extracting edges.
inline Block sectionBlock(const QString& file){
    const auto part=document::PartDocument::load(std::filesystem::path(file.toStdU16String()));
    if(part.sketches.size()!=1)throw std::runtime_error("Expected one section sketch");
    return sectionGeometry(part.sketches.front().evaluated_profile_sketch());
}

inline void centerlines(Block& block,double length){
    for(QPointF p:{QPointF(length,0),QPointF(0,length)}){
        Shape s{Kind::Line,{-p,p}};s.layer="03-CENTER";block.members.append(s);
    }
}
inline Block sprocketBlock(const SpurOptions& o,const document::sprocket::Profile& g){
    document::gear_geometry::require(o.bore>=0.&&o.bore<2.*g.root,"Bore exceeds the root circle");
    Block block;
    auto circle=[&](double radius,QString layer="0"){
        Shape s{Kind::Circle,{{}}};s.radius=radius;s.layer=layer;block.members.append(s);
    };
    if(o.teeth)block=sectionGeometry(document::sprocket::section("dxf",o.gear));
    else circle(g.tip);
    if(o.bore>0.)circle(o.bore*.5);
    if(o.root)circle(g.root,"02-THIN");
    if(o.pitch)circle(g.pitch,"03-CENTER");
    if(o.axes)centerlines(block,g.tip+g.seat);
    return block;
}

inline Shape sectionArc(QPointF center,double radius,double start,double span){
    Shape s{Kind::Arc,{center}};s.radius=radius;s.start=start;s.span=span;return s;
}

// The catalogue depths refer to the uncut diameter, not the chord where
// the two flanks meet the circle. Retain the actual bottom corner radii.
inline Block keywayBlock(const document::MechKeywayParameters& key,double diameter,bool axes){
    const double r=diameter*.5,w=key.width*.5,f=key.bottom_radius;
    const int side=key.internal?1:-1;
    const auto floor=r+side*key.depth,wall=floor-side*f;
    if(!(w>f&&f>=0.&&r>w&&floor>0.))throw std::invalid_argument("Invalid keyway dimensions");
    const double y=std::sqrt((r-w)*(r+w)),a=qRadiansToDegrees(std::atan2(w,y));
    if((wall-y)*side<=0.)throw std::invalid_argument("Invalid keyway depth");
    Block block;
    block.members<<sectionArc({},r,90.+a,360.-2.*a);
    for(int sign:{-1,1}){
        block.members<<Shape{Kind::Line,{{sign*w,y},{sign*w,wall}}};
        if(f>0.)block.members<<sectionArc({sign*(w-f),wall},f,
            key.internal?(sign>0?0.:90.):(sign>0?270.:180.),90.);
    }
    block.members<<Shape{Kind::Line,{{f-w,floor},{w-f,floor}}};
    if(axes)centerlines(block,std::max(r,floor)+2.);
    return block;
}

inline Block straightSplineBlock(const document::MechSplineParameters& params,bool axes){
    if(document::spline_family(params.catalogue)!=document::SplineFamily::Straight)
        throw std::invalid_argument("Expected a straight-sided spline");
    auto tool=document::spline_tool_section("dxf",params);
    // Keep the exact Part root and its tangent fillets. Clip each working
    // flank to the stock circle and discard the cutter closing segment.
    const double radius=.5*(params.internal?params.minor_diameter:params.major_diameter);
    const double step=360./params.teeth;
    std::erase_if(tool.segments,[](const auto& s){return s.id.ends_with(":mouth");});
    auto gap=sectionGeometry(tool);
    double halfGap=0.;
    int sides=0;
    for(auto& line:gap.members)if(line.kind==Kind::Line){
        const auto p=line.points.first(),v=line.points.last()-p;
        const double a=QPointF::dotProduct(v,v),b=QPointF::dotProduct(p,v);
        const double c=QPointF::dotProduct(p,p)-radius*radius;
        const auto discriminant=b*b-a*c;
        if(a<=0.||discriminant<=0.)throw std::invalid_argument("Missing spline flank intersection");
        const auto t=(-b+(params.internal?-1.:1.)*std::sqrt(discriminant))/a;
        if(!(t>0.&&t<=1.+1.e-10))throw std::invalid_argument("Spline flank outside stock");
        const auto q=p+v*t;
        line.points.last()=q;
        halfGap=qRadiansToDegrees(std::atan2(std::abs(q.x()),q.y()));
        ++sides;
    }
    if(sides!=2||halfGap<=0.||2.*halfGap>=step)throw std::invalid_argument("Invalid spline spacing");
    gap.members<<sectionArc({},radius,90.+halfGap,step-2.*halfGap);
    Block block;
    block.members.reserve(params.teeth*gap.members.size()+2);
    for(unsigned i=0;i<params.teeth;++i){
        QTransform rotation;rotation.rotate(i*step);
        for(const auto& edge:gap.members)block.members<<edge.moved(rotation);
    }
    if(axes)centerlines(block,params.major_diameter*.5+2.);
    return block;
}
}
