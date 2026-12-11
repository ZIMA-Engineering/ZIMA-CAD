#pragma once
#include <zima/document/rack_gear_geometry.hpp>
#include <zima/sketcher/sketch.hpp>

namespace zima::document {
inline sketcher::Sketch rack_gear_section(const std::string& owner,const gear_geometry::Parameters& parameters) {
    const gear_geometry::RackProfile p(parameters);
    auto s=sketcher::Sketch::create_default();s.id=owner+":rack-profile";s.owner_container_id=owner;s.plane_auto=false;
    const auto point=[&](const std::string& role,gear_geometry::Point value,bool construction=false) {
        const auto id=s.id+":"+role;s.points.push_back({id,value.x,value.y,true,construction});return id;
    };
    auto current=point("left-root",{-p.length/2,p.root});const auto first=current;
    const auto line=[&](const std::string& role,gear_geometry::Point value) {
        const auto* previous=s.find_point(current);
        if(std::hypot(previous->x-value.x,previous->y-value.y)<1e-12*parameters.module)return;
        const auto end=point(role+":end",value);s.segments.push_back({s.id+":"+role,current,end});current=end;
    };
    const auto arc=[&](const std::string& role,gear_geometry::Point center,gear_geometry::Point end,double from,double to) {
        const auto center_id=point(role+":center",center,true),end_id=point(role+":end",end);
        s.arcs.push_back({s.id+":"+role,center_id,current,end_id,p.radius,from,to});current=end_id;
    };
    for(unsigned i=0;i<parameters.teeth;++i) {
        const auto prefix="tooth:"+std::to_string(i)+":";
        const double left=-p.length/2+i*p.pitch,right=left+p.pitch;
        line(prefix+"left-floor",{left+p.cx,p.root});
        if(p.radius>0)arc(prefix+"left-root",{left+p.cx,p.cy},{left+p.join_x,p.join_y},-gear_geometry::pi/2,-p.alpha);
        line(prefix+"left-flank",{left+p.tip_x,p.top});
        line(prefix+"tip",{right-p.tip_x,p.top});
        line(prefix+"right-flank",{right-p.join_x,p.join_y});
        if(p.radius>0)arc(prefix+"right-root",{right-p.cx,p.cy},{right-p.cx,p.root},gear_geometry::pi+p.alpha,3*gear_geometry::pi/2);
    }
    line("right-floor",{p.length/2,p.root});
    line("right-end",{p.length/2,p.bottom});line("back",{-p.length/2,p.bottom});
    s.segments.push_back({s.id+":left-end",current,first});
    s.validate();return s;
}
}
