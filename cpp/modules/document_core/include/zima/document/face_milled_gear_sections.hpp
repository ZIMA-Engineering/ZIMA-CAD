#pragma once
#include <zima/document/face_milled_gear_parameters.hpp>
#include <zima/kernel/face_milled_gear_domain.hpp>
#include <zima/sketcher/sketch.hpp>

namespace zima::document {
// Persist the real blank meridian in its ordinary XZ revolution Sketch.
// Its generating cutter law remains the mathematical definition of the teeth.
inline sketcher::Sketch face_milled_blank(const std::string& owner,const gear_geometry::Parameters& p,double low,double high) {
    const kernel::gearing::FaceMilledGearDomain d(gear_geometry::face_milled_parameters(p),p.face_milled_wheel,-low,high);
    const unsigned member=p.face_milled_wheel?1:0;
    const auto point=[&](double station,double h) {
        const double s=d.radius+station;
        return std::array{s*std::sin(d.delta)+h*std::cos(d.delta),
            -(s*std::cos(d.delta)-h*std::sin(d.delta)-d.axis_origin)};
    };
    const auto a=point(low,d.envelope.pitch.addendum[member]),b=point(high,d.envelope.pitch.addendum[member]);
    const auto c=point(high,-d.envelope.pitch.dedendum[member]),f=point(low,-d.envelope.pitch.dedendum[member]);
    const std::array points{a,b,c,std::array{0.,c[1]},std::array{0.,f[1]},f};
    constexpr std::array names{"toe-tip","heel-tip","heel-root","heel-axis","toe-axis","toe-root"};
    auto sketch=sketcher::Sketch::create_default();sketch.id=owner+":face-milled-blank";
    sketch.owner_container_id=owner;sketch.plane_auto=false;
    for(unsigned i=0;i<points.size();++i)sketch.points.push_back({sketch.id+":"+names[i],points[i][0],points[i][1],true,false});
    for(unsigned i=0;i<points.size();++i)sketch.segments.push_back({sketch.id+":edge:"+std::to_string(i),
        sketch.id+":"+names[i],sketch.id+":"+names[(i+1)%points.size()]});
    sketch.points.push_back({sketch.id+":axis-start",0,-1,true,true});
    sketch.points.push_back({sketch.id+":axis-end",0,1,true,true});
    sketch.segments.push_back({sketch.id+":axis",sketch.id+":axis-start",sketch.id+":axis-end",true});
    sketch.set_segment_centerline(sketch.id+":axis",true);
    sketch.validate();return sketch;
}
}
