#pragma once
#include <zima/workspace/route_elbows.hpp>

namespace zima::workspace::frame {
inline constexpr auto gasket_series="GSK-EN1514-1-IBC-PN16";
inline std::string flange_series(int holes){
    return std::format("FL-EN1092-1-01-B1-PN16-{:02}H",holes);
}
inline constexpr int drilling_options[]={4,8,12,16,20};

struct FlangeSize {
    std::string series,variant;
    int holes{};
    double pipe{},outside{},bore{},depth{},pitch{},face{},raised{},hole{};
};
using FlangeCatalogue=std::vector<FlangeSize>;
[[noreturn]] inline void unsupported_flange(){throw std::runtime_error("No matching flange set.");}

inline FlangeCatalogue flange_catalogue(const std::map<std::string,std::filesystem::path>& paths){
    FlangeCatalogue result;
    for(int count:{0,4,8,12,16,20}){
        const std::string series=count?flange_series(count):gasket_series;
        if(!paths.contains(series))continue;
        const auto table=document::parse_family_table(document::PartDocument::load(paths.at(series)).family_table);
        if(table.columns.size()!=(count?9:4))unsupported_flange();
        for(const auto& row:table.instances){
            const auto num=[&](int i){
                const auto& text=row.values.at(table.columns[i]);
                double v{};
                const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),v);
                if(error!=std::errc{}||end!=text.data()+text.size()||!std::isfinite(v)||v<=0.)unsupported_flange();
                return v;
            };
            FlangeSize size{series,row.name,count,num(1),num(2),num(3)};
            if(count){
                size.depth=num(4);size.pitch=num(5);size.face=num(6);size.raised=num(7);size.hole=num(8);
                if(size.depth<=size.raised||size.pipe>=size.bore||size.face<=size.bore||
                   size.pitch-size.hole<=size.face||size.pitch+size.hole>=size.outside)unsupported_flange();
            }
            if(size.outside<=size.bore)unsupported_flange();
            result.push_back(std::move(size));
        }
    }
    return result;
}

struct FlangeLayer {
    std::size_t run{};
    FlangeSize size;
    assembly::FramePosition position;
    assembly::ComponentPlacement placement;
    Point clock;
};

// The two bolt circles share the same radial datum. The named end determines
// both the measuring direction and which insertion stays with each flange.
inline std::vector<FlangeLayer> design_flange_sets(const assembly::FrameDefinition& input,
        std::span<const Member> members,const FlangeCatalogue& catalogue,Fittings& fittings){
    using namespace kernel::sheet_material;
    std::vector<FlangeLayer> result;
    if(input.route->flange_sets.empty())return result;
    if(members.size()!=input.positions.size())unsupported_flange();
    const auto existing=inspect_seats(members,fittings);
    std::map<std::size_t,std::vector<std::pair<double,double>>> occupied;
    for(const auto& set:input.route->flange_sets){
        const auto run=std::ranges::find(input.positions,set.run,&assembly::FramePosition::occurrence);
        if(run==input.positions.end())unsupported_flange();
        const auto i=std::size_t(run-input.positions.begin());
        const auto& m=members[i];
        const bool start=set.endpoint==run->first_point;
        if((!start&&set.endpoint!=run->last_point)||m.bend_radius_mm||!m.settings.section.tube()||
           m.manual||!run->master.empty()||!(set.installed_mm>0.))unsupported_flange();
        const auto match=[&](const FlangeSize& f){
            return std::abs(f.pipe-m.settings.section.width_mm)<=truss::tolerance_mm;
        };
        const auto flange=std::ranges::find_if(catalogue,[&](const auto& f){
            return f.holes&&(!set.drilling||f.holes==set.drilling)&&match(f);
        });
        if(flange==catalogue.end())unsupported_flange();
        const auto gasket=std::ranges::find_if(catalogue,[&](const auto& g){
            return !g.holes&&match(g)&&g.variant==flange->variant;
        });
        if(gasket==catalogue.end()||gasket->outside>flange->pitch-flange->hole||
           gasket->bore>=flange->face||gasket->outside<=flange->bore)unsupported_flange();
        const double half=set.installed_mm*.5,depth=flange->depth;
        const auto t=(set.station_mm-m.endpoint_reach_mm)*(start?1.:-1.);
        const auto low=t-half-depth,high=t+half+depth;
        double left=-m.reach_mm[0],right=m.reach_mm[1];
        for(const auto& seat:existing.cuts[i]){
            if(seat.station<t)left=seat.start?seat.station:t;
            else {right=seat.start?t:seat.station;break;}
        }
        for(const auto& [a,b]:occupied[i]){
            if(b<=t)left=std::max(left,b);
            else right=std::min(right,a);
        }
        if(!(low>left+truss::tolerance_mm&&high<right-truss::tolerance_mm))
            throw FittingClearanceError(i,std::max({0.,left-low,high-right}));
        occupied[i].emplace_back(low,high);
        const auto z=mul(m.tangent,start?1.:-1.);
        const auto angle=set.roll_degrees*std::numbers::pi/180.;
        const auto x=add(mul(m.transverse,std::cos(angle)),mul(cross(z,m.transverse),std::sin(angle)));
        const auto center=add(m.midpoint,mul(m.tangent,t));
        const auto at=[&](double s){return add(center,mul(z,s));};
        const PortFrame face{{0,0,depth},{0,0,1},Point{1,0,0}},back{{},{0,0,-1},Point{1,0,0}};
        const std::array layers{component_set::Layer{face,back}};
        const auto joint=component_set::joint({center,z,x},set.installed_mm,layers,layers,set.insertion_mm);
        if(!joint)unsupported_flange();
        const auto& ends=joint->pipe_ends;
        if(!fittings.emplace(set.occurrences[1],std::vector<PortFrame>{ends[0],ends[1]}).second)invalid_seat();
        for(int j:{0,1,2}){
            const auto& size=j==1?*gasket:*flange;
            auto& layer=result.emplace_back();
            layer.run=i;layer.size=size;layer.clock=x;
            layer.placement=j==0?joint->first.placements.front():j==2?joint->second.placements.front():
                component_set::placement(at(-half),x,cross(z,x),z);
            auto& p=layer.position;
            p.sketch=run->sketch;p.occurrence=set.occurrences[j];p.segment=p.occurrence+"/joint";
            p.first_point=p.segment+"/A";p.last_point=p.segment+"/B";
            p.section=size.series+" "+size.variant;p.width=p.height=size.outside;
            p.reach.fill(j==1?half:.5*depth);
            p.first=at(j==0?-half-depth:j==1?-half:half+depth);
            p.last=at(j==0?-half:half);
            p.roll_degrees=set.roll_degrees;
        }
    }
    return result;
}
} // namespace zima::workspace::frame
