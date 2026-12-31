#pragma once
#include <zima/document/print_study.hpp>
#include <zima/document/placement_json.hpp>
#include <algorithm>
#include <set>
#include <cmath>
#include <stdexcept>

namespace zima::document {
inline void validate_print_studies(const std::vector<PrintStudy>& rows){
    std::set<std::string> ids;
    for(const auto& row:rows){
        if(row.id.empty()||!ids.insert(row.id).second||row.name.empty()||row.body_id.empty()||
           row.filament.empty()||row.color.size()!=7||row.color.front()!='#'||
           row.color.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos||
           ((row.supports||!row.simulations.empty())&&!row.plate))
            throw std::invalid_argument("Invalid 3D print setup.");
        for(const auto& sim:row.simulations){
            if(sim.id.empty()||!ids.insert(sim.id).second||sim.name.empty()||sim.printer.empty()||
               !std::isfinite(sim.height)||sim.height<.1||sim.height>.3||
               sim.fill_percent<1||sim.fill_percent>100||sim.feed_percent<10||sim.feed_percent>100)
                throw std::invalid_argument("Invalid 3D print setup.");
        }
        if(!row.plate)continue;
        const auto& p=*row.plate;
        for(double v:{p.x,p.y,p.z,p.rotation_x,p.rotation_y,p.rotation_z,
                p.absolute_rotation_x,p.absolute_rotation_y,p.absolute_rotation_z,
                p.rotation_offset_x,p.rotation_offset_y,p.rotation_offset_z})
            if(!std::isfinite(v))throw std::invalid_argument("Invalid 3D print setup.");
    }
}
inline nlohmann::json store_print_studies(const std::vector<PrintStudy>& rows){
    validate_print_studies(rows);
    auto json=nlohmann::json::array();
    for(const auto& row:rows){
        auto simulations=nlohmann::json::array();
        for(const auto& s:row.simulations)
            simulations.push_back({{"id",s.id},{"name",s.name},{"printer",s.printer},
                {"height",s.height},{"fill_percent",s.fill_percent},{"feed_percent",s.feed_percent}});
        json.push_back({{"id",row.id},{"name",row.name},{"body",row.body_id},
            {"plate",row.plate?nlohmann::json(*row.plate):nlohmann::json(nullptr)},
            {"filament",row.filament},{"color",row.color},{"supports",row.supports},
            {"simulations",std::move(simulations)}});
    }
    return json;
}
inline std::vector<PrintStudy> read_print_studies(const nlohmann::json& json){
    if(!json.is_array()||json.empty())throw std::invalid_argument("Invalid 3D print setup.");
    std::vector<PrintStudy> rows;
    for(const auto& data:json){
        PrintStudy row;
        data.at("id").get_to(row.id);data.at("name").get_to(row.name);data.at("body").get_to(row.body_id);
        if(!data.at("plate").is_null())row.plate=data.at("plate").get<Placement>();
        data.at("filament").get_to(row.filament);data.at("color").get_to(row.color);
        data.at("supports").get_to(row.supports);
        const auto& simulations=data.at("simulations");
        if(!simulations.is_array())throw std::invalid_argument("Invalid 3D print setup.");
        for(const auto& item:simulations){
            PrintSimulation sim;
            item.at("id").get_to(sim.id);item.at("name").get_to(sim.name);
            item.at("printer").get_to(sim.printer);item.at("height").get_to(sim.height);
            for(const auto* field:{"feed_percent","fill_percent"}){
                const auto& v=item.at(field);
                if(!v.is_number_integer()||v<1||v>100)throw std::invalid_argument("Invalid 3D print setup.");
            }
            item.at("fill_percent").get_to(sim.fill_percent);item.at("feed_percent").get_to(sim.feed_percent);
            row.simulations.push_back(std::move(sim));
        }
        rows.push_back(std::move(row));
    }
    validate_print_studies(rows);
    return rows;
}
} // namespace zima::document
