#pragma once
#include <zima/document/press_brake_study.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <set>
#include <stdexcept>

namespace zima::document {
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BrakeTool,id,source,variant,start_mm,length_mm,reverse)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BrakeStation,id,punches,dies,support_span_mm,shoulder_mm,nose_mm,lift_mm)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BrakeStep,bend_id,station_id,reverse,locked)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BrakeStudy,id,name,body_id,machine,clearance_mm,stations,order)

inline void validate_brake_studies(const std::vector<BrakeStudy>& studies){
    const auto require=[](bool pass){if(!pass)throw std::invalid_argument("Invalid press brake study.");};
    const auto valid=[](double x){return std::isfinite(x)&&x>=0.;};
    std::set<std::string> ids;
    for(const auto& study:studies){
        require(!study.id.empty()&&ids.insert(study.id).second&&!study.name.empty()&&!study.body_id.empty()&&
                valid(study.clearance_mm));
        std::set<std::string> stations,bends;
        for(const auto& station:study.stations){
            require(!station.id.empty()&&stations.insert(station.id).second&&
                valid(station.support_span_mm)&&station.support_span_mm>0.&&valid(station.shoulder_mm)&&
                valid(station.nose_mm)&&valid(station.lift_mm)&&station.lift_mm>0.);
            for(const auto* tools:{&station.punches,&station.dies}){
                require(!tools->empty());
                std::set<std::string> instances;
                for(const auto& tool:*tools)
                    require(!tool.id.empty()&&instances.insert(tool.id).second&&!tool.source.empty()&&
                        std::isfinite(tool.start_mm)&&valid(tool.length_mm)&&tool.length_mm>0.);
            }
        }
        // Deleted source Bends are repairable references, not malformed files.
        for(const auto& step:study.order)
            require(!step.bend_id.empty()&&bends.insert(step.bend_id).second&&stations.contains(step.station_id));
    }
}
inline nlohmann::json store_brake_studies(const std::vector<BrakeStudy>& studies){
    validate_brake_studies(studies);
    return studies;
}
inline std::vector<BrakeStudy> read_brake_studies(const nlohmann::json& rows){
    if(!rows.is_array())throw std::invalid_argument("Invalid press brake study.");
    auto result=rows.get<std::vector<BrakeStudy>>();
    validate_brake_studies(result);
    return result;
}
}
