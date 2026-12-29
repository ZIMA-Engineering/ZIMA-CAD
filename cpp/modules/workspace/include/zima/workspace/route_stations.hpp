// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/workspace/routing.hpp>
#include <zima/workspace/component_set.hpp>

namespace zima::workspace::frame {
struct StationPorts {
    std::array<std::string,2> names;
    std::array<PortFrame,2> frames;
};

inline StationPorts station_ports(const Workspace& live,const assembly::AssemblyDocument& doc,
                                  const std::string& route,const std::string& id){
    const auto* part=doc.find_occurrence(id);
    if(!part||part->source_missing||part->suppressed||part->derived_copy||!doc.history_visible(id)||
       !part->placement_valid||!part->placement_references.empty()||!part->positions.empty()||
       doc.owns_component_result(id))invalid_seat();
    for(const auto& frame:doc.frames){
        for(const auto& p:frame.positions)if(p.occurrence==id)invalid_seat();
        if(frame.route&&frame.id!=route&&std::ranges::find(frame.route->included,id)!=frame.route->included.end())
            invalid_seat();
    }
    for(const auto& set:doc.component_sets)for(const auto& side:set.sides)
        for(const auto& item:side)if(item.occurrence==id)invalid_seat();
    // Resolve both named frames in the source coordinates. Repeated
    // regenerations must not accumulate rotations from the previous pose.
    assembly::AssemblyDocument probe;
    probe.components.push_back(*part);
    probe.components.back().placement={};
    assembly::FrameDefinition request;
    request.route.emplace().included.push_back(id);
    StationPorts result;
    const auto resolved=fixed_fittings(live,probe,request,[&](const auto&,const auto& model){
        const auto ports=document::RelationProgram(model.relations).routing_ports();
        if(ports.size()!=2||ports[0].name.empty()||ports[1].name.empty()||ports[0].name==ports[1].name)
            invalid_seat();
        result.names={ports[0].name,ports[1].name};
    });
    const auto& pair=resolved.at(id);
    result.frames={pair[0],pair[1]};
    return result;
}

struct StationPlacement {
    assembly::ComponentPlacement pose;
    std::vector<PortFrame> seats;
};
inline StationPlacement locate_station(const assembly::RouteStation& station,const assembly::FramePosition& run,
                                        const Member& m,const StationPorts& ports,std::size_t index){
    using namespace kernel::sheet_material;
    const int first=station.near_port==ports.names[0]?0:1;
    const bool start=station.endpoint==run.first_point;
    if(station.run!=run.occurrence||(!start&&station.endpoint!=run.last_point)||
       ports.names[first]!=station.near_port||ports.names[1-first]!=station.far_port||
       m.bend_radius_mm||m.spline||m.manual||!m.settings.section.tube()||!run.master.empty()||
       !std::isfinite(station.station_mm)||station.station_mm<0.||
       !std::isfinite(station.roll_degrees)||std::abs(station.roll_degrees)>360.)invalid_seat();
    const auto& a=ports.frames[first];
    const auto& b=ports.frames[1-first];
    const auto length=dot(sub(b.point,a.point),b.outward);
    const auto distance=(station.station_mm-m.endpoint_reach_mm)*(start?1.:-1.);
    const auto margin=std::min(distance+m.reach_mm[0],m.reach_mm[1]-distance)-length*.5;
    if(!(margin>truss::tolerance_mm))throw FittingClearanceError(index,std::max(0.,-margin));
    const auto z=mul(m.tangent,start?1.:-1.);
    const auto angle=station.roll_degrees*std::numbers::pi/180.;
    const auto x=add(mul(m.transverse,std::cos(angle)),mul(cross(z,m.transverse),std::sin(angle)));
    const auto center=add(m.midpoint,mul(m.tangent,distance));
    const PortFrame anchor{sub(center,mul(z,length*.5)),z,x};
    const std::array layers{component_set::Layer{a,b}};
    const auto placed=component_set::stack(anchor,layers);
    if(!placed)invalid_seat();
    StationPlacement result{placed->placements.front(),std::vector<PortFrame>(2)};
    result.seats[first]={anchor.point,mul(z,-1.),anchor.clocking};
    result.seats[1-first]=placed->end;
    return result;
}
template<class ReadPorts>
inline auto design_stations(const assembly::FrameDefinition& input,std::span<const Member> members,
                            Fittings& fittings,ReadPorts&& read){
    std::map<std::string,assembly::ComponentPlacement> poses;
    for(const auto& station:input.route->stations){
        const auto run=std::ranges::find(input.positions,station.run,&assembly::FramePosition::occurrence);
        if(run==input.positions.end()||members.size()!=input.positions.size()||
           std::ranges::find(input.route->included,station.occurrence)==input.route->included.end())invalid_seat();
        const auto i=std::size_t(run-input.positions.begin());
        auto placed=locate_station(station,*run,members[i],read(station.occurrence),i);
        if(!poses.emplace(station.occurrence,placed.pose).second)invalid_seat();
        fittings[station.occurrence]=std::move(placed.seats);
    }
    return poses;
}
} // namespace zima::workspace::frame
