#pragma once
#include <zima/document/gear_geometry.hpp>
#include <zima/sketcher/sketch.hpp>

namespace zima::document {
inline sketcher::Sketch herringbone_groove_blank(const std::string& owner,
        const gear_geometry::Parameters& p,double low,double high) {
    using namespace gear_geometry;
    const Profile profile(p);const double half=p.herringbone_groove_width/2;
    const double bottom=profile.rf-p.herringbone_groove_depth;
    require(p.herringbone_groove_width>0&&low< -half&&high>half&&bottom>0,
        "Central groove must leave two positive tooth widths and a positive root core");
    auto sketch=sketcher::Sketch::create_default();sketch.id=owner+":grooved-blank";
    sketch.owner_container_id=owner;sketch.plane_auto=false;
    sketch.plane=sketcher::SketchPlane::XZ;sketch.refresh_default_frame();
    const std::array<Point,8> points{{{0,-low},{profile.ra,-low},{profile.ra,half},{bottom,half},
        {bottom,-half},{profile.ra,-half},{profile.ra,-high},{0,-high}}};
    constexpr std::array names{"negative-axis","negative-tip","negative-shoulder","negative-groove",
        "positive-groove","positive-shoulder","positive-tip","positive-axis"};
    const auto id=[&](const std::string& name){return sketch.id+":"+name;};
    for(unsigned i=0;i<points.size();++i)sketch.points.push_back({id(names[i]),points[i].x,points[i].y,true,false});
    for(unsigned i=0;i<points.size();++i)sketch.segments.push_back({id("edge:"+std::string(names[i])),
        id(names[i]),id(names[(i+1)%points.size()])});
    sketch.segments.push_back({id("axis"),id(names.front()),id(names.back()),true,true});
    sketch.set_segment_centerline(id("axis"),true);
    sketch.validate();return sketch;
}
}
