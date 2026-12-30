#pragma once
#include <zima/assembly/frame_definition.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <numbers>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace zima::assembly::detail {
inline void validate_frames(const std::vector<FrameDefinition>& frames) {
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Invalid Assembly Container data");};
    std::set<std::string> ids,occurrences,stationed;
    for(const auto& frame:frames){
        require(!frame.id.empty()&&ids.insert(frame.id).second&&(!frame.positions.empty()||(frame.unresolved&&(frame.route||frame.division))));
        std::set<std::string> sketches,masters;
        for(const auto& id:frame.sketches)require(!id.empty()&&sketches.insert(id).second);
        auto check_positions=[&](const std::vector<FramePosition>& positions,std::set<std::string>& keys){
        std::set<std::pair<std::string,std::string>> lines;
        for(const auto& p:positions){
            require(sketches.contains(p.sketch)&&!p.segment.empty()&&lines.emplace(p.sketch,p.segment).second);
            require(!p.occurrence.empty()&&keys.insert(p.occurrence).second&&
                !p.section.empty()&&p.width>0&&p.height>0);
            for(double d:{p.width,p.height,p.height_offset_mm,p.corrections[0],p.corrections[1],p.first.x,p.first.y,p.first.z,
                    p.last.x,p.last.y,p.last.z,p.reach[0],p.reach[1],p.slope[0],p.slope[1]})require(std::isfinite(d));
            require(std::isfinite(p.roll_degrees)&&std::abs(p.roll_degrees)<=360.&&(!p.quarter_turn||p.roll_degrees==0.));
            for(auto gap:p.profile_gap_mm)if(gap)require(std::isfinite(*gap)&&*gap>=0.);
            require(p.copy_orientation>=0&&p.copy_orientation<=4&&(!p.copy_orientation||!p.master.empty()));
            if(p.arc.sweep!=0.){
                using namespace kernel;
                const auto& [center,n,angle]=p.arc;
                const auto v=dimension_sub(p.first,center);
                constexpr double tolerance_mm=1.e-6;
                require(std::abs(angle)<2.*std::numbers::pi&&std::abs(dimension_dot(n,n)-1.)<2.e-10&&
                    std::abs(dimension_dot(n,v))<=tolerance_mm&&dimension_dot(v,v)>tolerance_mm*tolerance_mm);
                const auto rotated=dimension_add(dimension_scale(v,std::cos(angle)),
                    dimension_scale(dimension_cross(n,v),std::sin(angle)));
                const auto error=dimension_sub(dimension_add(center,rotated),p.last);
                require(std::hypot(error.x,error.y,error.z)<=tolerance_mm);
            }else require(p.arc==FrameArc{});
            if(p.master.empty())masters.insert(p.occurrence);
            else require(masters.contains(p.master));
        }
        };
        check_positions(frame.positions,occurrences);
        if(frame.division){
            require(!frame.route&&!frame.division->runs.empty());
            masters.clear();
            std::set<std::string> designs;
            check_positions(frame.division->runs,designs);
            if(!frame.unresolved){
                std::size_t i=0;
                for(const auto& run:frame.division->runs){
                    require(i<frame.positions.size()&&frame.positions[i].occurrence==run.occurrence);
                    std::size_t piece=0;
                    do{
                        const auto& p=frame.positions[i++];
                        require(p.sketch==run.sketch&&p.section==run.section&&
                            p.segment==FrameDivision::segment(run,piece++));
                    }while(i<frame.positions.size()&&!designs.contains(frame.positions[i].occurrence));
                }
                require(i==frame.positions.size());
            }
        }
        if(frame.route){
            require(!frame.route->runs.empty());
            if(auto m=frame.route->minimum_mm)require(std::isfinite(*m)&&*m>=0.);
            if(auto m=frame.route->maximum_mm)require(std::isfinite(*m)&&*m>0.);
            masters.clear();
            check_positions(frame.route->runs,occurrences);
            std::set<std::string> seen;
            for(const auto& id:frame.route->included)require(!id.empty()&&seen.insert(id).second&&!occurrences.contains(id));
            for(const auto& p:frame.route->runs)require(p.master.empty());
            for(const auto& station:frame.route->stations){
                require(seen.contains(station.occurrence)&&stationed.insert(station.occurrence).second&&
                    !station.run.empty()&&!station.endpoint.empty()&&!station.near_port.empty()&&
                    !station.far_port.empty()&&station.near_port!=station.far_port&&
                    std::isfinite(station.station_mm)&&station.station_mm>=0.&&
                    std::isfinite(station.roll_degrees)&&std::abs(station.roll_degrees)<=360.);
                if(!frame.unresolved)require(std::ranges::any_of(frame.route->runs,[&](const auto& p){
                    return p.occurrence==station.run&&p.arc.sweep==0.&&
                           (p.first_point==station.endpoint||p.last_point==station.endpoint);
                }));
            }
            for(const auto& set:frame.route->flange_sets){
                require(!set.run.empty()&&!set.endpoint.empty()&&std::isfinite(set.station_mm)&&set.station_mm>=0.&&
                    std::isfinite(set.installed_mm)&&set.installed_mm>0.&&std::isfinite(set.roll_degrees)&&
                    std::abs(set.roll_degrees)<=360.&&set.drilling>=0&&set.drilling<=20);
                for(double d:set.insertion_mm)require(std::isfinite(d)&&d>=0.);
                for(const auto& id:set.occurrences){
                    require(!id.empty()&&seen.insert(id).second);
                    if(!frame.unresolved)require(std::ranges::any_of(frame.positions,[&](const auto& p){
                        return p.occurrence==id&&p.master.empty()&&p.arc.sweep==0.;
                    }));
                }
                if(!frame.unresolved)require(std::ranges::any_of(frame.route->runs,[&](const auto& p){
                    return p.occurrence==set.run&&p.arc.sweep==0.&&(p.first_point==set.endpoint||p.last_point==set.endpoint);
                }));
            }
            std::set<std::string> occupied;
            for(const auto& elbow:frame.route->elbows){
                require(!elbow.occurrence.empty()&&seen.insert(elbow.occurrence).second);
                for(const auto& end:elbow.ends)require(!end.empty()&&occupied.insert(end).second);
                if(frame.unresolved)continue;
                const FramePosition* member=nullptr;
                for(const auto& p:frame.positions)if(p.occurrence==elbow.occurrence)member=&p;
                require(member&&member->master.empty()&&member->arc.sweep>0&&member->arc.sweep<std::numbers::pi);
                for(const auto& end:elbow.ends)require(std::ranges::any_of(frame.route->runs,[&](const auto& run){
                    return run.arc.sweep==0.&&(end==run.occurrence+"/"+run.first_point||end==run.occurrence+"/"+run.last_point);
                }));
            }
        }
        std::set<std::vector<std::string>> keys;
        for(const auto& g:frame.gaps)require(g.supports.size()>=2&&std::isfinite(g.distance)&&g.distance>=0&&
            keys.insert(g.supports).second);
    }
}
inline nlohmann::json save_frames(const std::vector<FrameDefinition>& frames){
    validate_frames(frames);
    using J=nlohmann::json;
    J result=J::array();
    auto xyz=[](kernel::Vec3 p){return J::array({p.x,p.y,p.z});};
    for(const auto& f:frames){
        auto write_positions=[&](const auto& rows){
        J positions=J::array();
        for(const auto& p:rows){
            positions.push_back({
                {"sketch",p.sketch},{"segment",p.segment},{"first_point",p.first_point},{"last_point",p.last_point},
                {"occurrence",p.occurrence},{"master",p.master},{"section",p.section},{"width",p.width},{"height",p.height},
                {"corrections",p.corrections},{"quarter_turn",p.quarter_turn},{"first",xyz(p.first)},{"last",xyz(p.last)},
                {"source_stamp",p.source_stamp},{"reach",p.reach},{"slope",p.slope}});
            if(p.roll_degrees!=0.)positions.back()["roll_degrees"]=p.roll_degrees;
            if(p.copy_orientation)positions.back()["copy_orientation"]=p.copy_orientation;
            for(int i:{0,1})if(p.profile_gap_mm[i])
                positions.back()[i?"last_profile_gap_mm":"first_profile_gap_mm"]=*p.profile_gap_mm[i];
            if(p.height_offset_mm!=0.)positions.back()["height_offset_mm"]=p.height_offset_mm;
            if(p.arc.sweep!=0.)positions.back()["arc"]={{"center",xyz(p.arc.center)},
                {"normal",xyz(p.arc.normal)},{"sweep",p.arc.sweep}};
        }
        return positions;
        };
        J gaps=J::array();
        for(const auto& g:f.gaps)gaps.push_back({{"supports",g.supports},{"distance",g.distance}});
        result.push_back({{"id",f.id},{"sketches",f.sketches},{"positions",write_positions(f.positions)},{"gaps",gaps}});
        if(f.division)result.back()["division"]={{"equal",f.division->equal},{"runs",write_positions(f.division->runs)}};
        if(f.route)result.back()["route"]={{"version",1},{"runs",write_positions(f.route->runs)},{"included",f.route->included}};
        if(f.route&&!f.route->elbows.empty()){
            auto& route=result.back()["route"];route["version"]=2;
            for(const auto& elbow:f.route->elbows)
                route["elbows"].push_back({{"ends",elbow.ends},{"occurrence",elbow.occurrence}});
        }
        if(f.route&&!f.route->flange_sets.empty()){
            auto& route=result.back()["route"];route["version"]=3;
            for(const auto& set:f.route->flange_sets)
                route["flange_sets"].push_back({{"run",set.run},{"endpoint",set.endpoint},{"occurrences",set.occurrences},
                    {"station_mm",set.station_mm},{"installed_mm",set.installed_mm},{"roll_degrees",set.roll_degrees},
                    {"insertion_mm",set.insertion_mm},{"drilling",set.drilling}});
        }
        if(f.route&&f.route->open_tees){
            auto& route=result.back()["route"];route["version"]=4;
            route["open_tees"]=true;
        }
        if(f.route&&!f.route->stations.empty()){
            auto& route=result.back()["route"];route["version"]=5;
            for(const auto& s:f.route->stations)
                route["stations"].push_back({{"run",s.run},{"endpoint",s.endpoint},{"occurrence",s.occurrence},
                    {"near_port",s.near_port},{"far_port",s.far_port},{"station_mm",s.station_mm},{"roll_degrees",s.roll_degrees}});
        }
        if(f.route&&f.route->minimum_mm)result.back()["route"]["minimum_mm"]=*f.route->minimum_mm;
        if(f.route&&f.route->maximum_mm)result.back()["route"]["maximum_mm"]=*f.route->maximum_mm;
        if(f.unresolved)result.back()["unresolved"]=true;
    }
    return result;
}
inline std::vector<FrameDefinition> read_frames(const nlohmann::json& data,int version){
    using J=nlohmann::json;
    auto list=[](const J& j)->const J&{
        if(!j.is_array())throw std::runtime_error("Invalid Assembly Container data");
        return j;
    };
    auto xyz=[&](const J& j){
        if(list(j).size()!=3)throw std::runtime_error("Invalid Assembly Container data");
        return kernel::Vec3{j.at(0),j.at(1),j.at(2)};
    };
    std::vector<FrameDefinition> frames;
    for(const auto& f:list(data)){
        auto& frame=frames.emplace_back();
        // 80 -> 81. Older frames were published only after success.
        if(version<81&&f.contains("unresolved"))throw std::runtime_error("Invalid Assembly Container data");
        frame.unresolved=version>=81&&f.value("unresolved",false);
        f.at("id").get_to(frame.id);
        f.at("sketches").get_to(frame.sketches);
        auto read_positions=[&](const J& rows){
        std::vector<FramePosition> positions;
        for(const auto& r:list(rows)){
            if(list(r.at("corrections")).size()!=2)throw std::runtime_error("Invalid Assembly Container data");
            // 79 -> 80. Legacy members are straight and centred on the sketch.
            if(version<80&&(r.contains("height_offset_mm")||r.contains("arc")))
                throw std::runtime_error("Invalid Assembly Container data");
            FrameArc arc;
            if(r.contains("arc")){
                const auto& a=r.at("arc");
                arc={xyz(a.at("center")),xyz(a.at("normal")),a.at("sweep")};
                if(arc.sweep==0.)throw std::runtime_error("Invalid Assembly Container data");
            }
            const auto height=version<80?0.:r.value("height_offset_mm",0.);
            positions.push_back(FramePosition{r.at("sketch"),r.at("segment"),r.at("first_point"),r.at("last_point"),
                r.at("occurrence"),r.at("master"),r.at("section"),r.at("width"),r.at("height"),
                r.at("corrections").get<std::array<double,2>>(),r.at("quarter_turn"),xyz(r.at("first")),xyz(r.at("last")),r.at("source_stamp"),
                r.at("reach").get<std::array<double,2>>(),r.at("slope").get<std::array<double,2>>(),height,arc});
            // 81 -> 82. The original quarter_turn flag is sufficient for
            // both legacy angles. Earlier positions have no explicit cope or copy transform.
            auto& p=positions.back();
            for(auto key:{"roll_degrees","copy_orientation","first_profile_gap_mm","last_profile_gap_mm"})
                if(r.contains(key)&&(version<82||!r.at(key).is_number()))
                    throw std::runtime_error("Invalid Assembly Container data");
            if(version>=82){
                p.roll_degrees=r.value("roll_degrees",0.);
                if(r.contains("copy_orientation")){
                    const auto& value=r.at("copy_orientation");
                    if(!value.is_number_integer()||value<1||value>4)throw std::runtime_error("Invalid Assembly Container data");
                    p.copy_orientation=value.get<int>();
                }
                if(r.contains("first_profile_gap_mm"))p.profile_gap_mm[0]=r.at("first_profile_gap_mm").get<double>();
                if(r.contains("last_profile_gap_mm"))p.profile_gap_mm[1]=r.at("last_profile_gap_mm").get<double>();
            }
        }
        return positions;
        };
        frame.positions=read_positions(f.at("positions"));
        // 84 -> 85. Legacy frames never divide, even if a stock limit is now available.
        frame.division.reset();
        if(f.contains("division")){
            if(version<85||f.contains("route"))throw std::runtime_error("Invalid Assembly Container data");
            const auto& d=f.at("division");
            frame.division=FrameDivision{d.at("equal").get<bool>(),read_positions(d.at("runs"))};
        }
        // Frame records without this versioned extension retain their previous
        // one-position-per-entity interpretation, including all older files.
        if(f.contains("route")){
            const auto& route=f.at("route");
            if(version<83||!route.at("version").is_number_integer()||route.at("version")<1||route.at("version")>5)
                throw std::runtime_error("Invalid Assembly Container data");
            frame.route.emplace().runs=read_positions(route.at("runs"));
            list(route.at("included")).get_to(frame.route->included);
            // v1 through v4 include components at their saved placements.
            // No station (or implied movement) is inferred during conversion.
            if(route.at("version")==5){
                if(version<84)throw std::runtime_error("Invalid Assembly Container data");
                for(const auto& s:list(route.at("stations")))
                    frame.route->stations.push_back({s.at("run"),s.at("endpoint"),s.at("occurrence"),
                        s.at("near_port"),s.at("far_port"),s.at("station_mm"),s.at("roll_degrees")});
                if(frame.route->stations.empty())throw std::runtime_error("Invalid Assembly Container data");
            }else if(route.contains("stations"))throw std::runtime_error("Invalid Assembly Container data");
            if(route.at("version")==4||(route.at("version")==5&&route.contains("open_tees"))){
                if(!route.contains("open_tees")||route.at("open_tees")!=true)
                    throw std::runtime_error("Invalid Assembly Container data");
                frame.route->open_tees=true;
            }else if(route.contains("open_tees"))throw std::runtime_error("Invalid Assembly Container data");
            if(route.at("version")==3||(route.at("version")>=4&&route.contains("flange_sets"))){
                for(const auto& s:list(route.at("flange_sets"))){
                    if(list(s.at("occurrences")).size()!=3||list(s.at("insertion_mm")).size()!=2||
                       !s.at("drilling").is_number_integer()||s.at("drilling")<0||s.at("drilling")>20)
                        throw std::runtime_error("Invalid Assembly Container data");
                    frame.route->flange_sets.push_back({s.at("run"),s.at("endpoint"),
                        s.at("occurrences").get<std::array<std::string,3>>(),s.at("station_mm"),s.at("installed_mm"),
                        s.at("roll_degrees"),s.at("insertion_mm").get<std::array<double,2>>(),s.at("drilling")});
                }
                if(frame.route->flange_sets.empty())throw std::runtime_error("Invalid Assembly Container data");
            }else if(route.contains("flange_sets"))throw std::runtime_error("Invalid Assembly Container data");
            if(route.at("version")==2||(route.at("version")>=3&&route.contains("elbows"))){
                for(const auto& e:list(route.at("elbows"))){
                    if(list(e.at("ends")).size()!=2)throw std::runtime_error("Invalid Assembly Container data");
                    frame.route->elbows.push_back({e.at("ends").get<std::array<std::string,2>>(),e.at("occurrence").get<std::string>()});
                }
                if(frame.route->elbows.empty())throw std::runtime_error("Invalid Assembly Container data");
            }else if(route.contains("elbows"))throw std::runtime_error("Invalid Assembly Container data");
            if(route.contains("minimum_mm"))frame.route->minimum_mm=route.at("minimum_mm").get<double>();
            if(route.contains("maximum_mm"))frame.route->maximum_mm=route.at("maximum_mm").get<double>();
        }
        for(const auto& g:list(f.at("gaps")))frame.gaps.push_back({g.at("supports").get<std::vector<std::string>>(),g.at("distance")});
    }
    validate_frames(frames);
    return frames;
}
} // namespace zima::assembly::detail
