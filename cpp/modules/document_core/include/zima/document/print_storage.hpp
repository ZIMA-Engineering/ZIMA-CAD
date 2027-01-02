#pragma once
#include <zima/document/print_study.hpp>
#include <zima/document/placement_json.hpp>
#include <algorithm>
#include <set>
#include <cmath>
#include <stdexcept>

namespace zima::document {
inline void validate_print_preset(const PrintPreset& p){
    if(p.printer.empty()||!std::isfinite(p.height)||p.height<.1||p.height>.3||
       p.fill_percent<1||p.fill_percent>100||p.feed_percent<10||p.feed_percent>100)
        throw std::invalid_argument("Invalid 3D print setup.");
    for(double limit:{p.width,p.depth,p.limit_z})
        if(!std::isfinite(limit)||limit<1||limit>10000)throw std::invalid_argument("Invalid 3D print setup.");
}
inline nlohmann::json store_print_preset(const PrintPreset& p){
    nlohmann::json data={{"printer",p.printer},{"height",p.height},{"fill_percent",p.fill_percent},{"feed_percent",p.feed_percent}};
    if(p.width!=160||p.depth!=112||p.limit_z!=100)data["volume"]={p.width,p.depth,p.limit_z};
    return data;
}
inline void read_print_preset(const nlohmann::json& data,PrintPreset& p,bool extended){
    data.at("printer").get_to(p.printer);data.at("height").get_to(p.height);
    for(const auto* field:{"feed_percent","fill_percent"}){
        const auto& v=data.at(field);
        if(!v.is_number_integer()||v<1||v>100)throw std::invalid_argument("Invalid 3D print setup.");
    }
    data.at("fill_percent").get_to(p.fill_percent);data.at("feed_percent").get_to(p.feed_percent);
    if(data.contains("volume")){
        const auto& v=data.at("volume");
        if(!extended||!v.is_array()||v.size()!=3)throw std::invalid_argument("Invalid 3D print setup.");
        v.at(0).get_to(p.width);v.at(1).get_to(p.depth);v.at(2).get_to(p.limit_z);
    }
}
inline void validate_print_studies(const std::vector<PrintStudy>& rows){
    std::set<std::string> ids;
    for(const auto& row:rows){
        if(row.id.empty()||!ids.insert(row.id).second||row.name.empty()||row.bodies.empty()||
           row.filament.empty()||row.color.size()!=7||row.color.front()!='#'||
           row.color.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos||
           ((row.supports||!row.simulations.empty())&&!row.plate))
            throw std::invalid_argument("Invalid 3D print setup.");
        std::set<std::string> bodies;
        if(!std::isfinite(row.minimum_gap)||row.minimum_gap<0||
           (row.bodies.size()<2&&(row.separate||row.minimum_gap!=0)))
            throw std::invalid_argument("Invalid 3D print setup.");
        for(const auto& item:row.bodies)
            if(item.id.empty()||!bodies.insert(item.id).second||!std::isfinite(item.x)||!std::isfinite(item.y)||
               (!row.separate&&(item.x!=0||item.y!=0)))
                throw std::invalid_argument("Invalid 3D print setup.");
        validate_print_preset(row.defaults);
        for(const auto& sim:row.simulations){
            validate_print_preset(sim);
            if(sim.id.empty()||!ids.insert(sim.id).second||sim.name.empty())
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
        for(const auto& s:row.simulations){
            auto item=store_print_preset(s);
            item["id"]=s.id;item["name"]=s.name;
            simulations.push_back(std::move(item));
        }
        json.push_back({{"id",row.id},{"name",row.name},
            {"plate",row.plate?nlohmann::json(*row.plate):nlohmann::json(nullptr)},
            {"filament",row.filament},{"color",row.color},{"supports",row.supports},
            {"simulations",std::move(simulations)}});
        auto& data=json.back();
        if(row.defaults!=PrintPreset{})data["defaults"]=store_print_preset(row.defaults);
        if(row.bodies.size()==1)data["body"]=row.bodies.front().id;
        else {
            data["separate"]=row.separate;
            data["minimum_gap"]=row.minimum_gap;
            auto& bodies=data["bodies"]=nlohmann::json::array();
            for(const auto& b:row.bodies)bodies.push_back({{"id",b.id},{"x",b.x},{"y",b.y}});
        }
    }
    return json;
}
inline std::vector<PrintStudy> read_print_studies(const nlohmann::json& json,bool extended){
    if(!json.is_array()||json.empty())throw std::invalid_argument("Invalid 3D print setup.");
    std::vector<PrintStudy> rows;
    for(const auto& data:json){
        PrintStudy row;
        data.at("id").get_to(row.id);data.at("name").get_to(row.name);
        if(data.contains("defaults")){
            if(!extended)throw std::invalid_argument("Invalid 3D print setup.");
            read_print_preset(data.at("defaults"),row.defaults,true);
        }
        if(data.contains("bodies")){
            const auto& bodies=data.at("bodies");
            if(!extended||data.contains("body")||!bodies.is_array()||bodies.size()<2)
                throw std::invalid_argument("Invalid 3D print setup.");
            data.at("separate").get_to(row.separate);
            data.at("minimum_gap").get_to(row.minimum_gap);
            for(const auto& b:bodies)
                row.bodies.push_back({b.at("id").get<std::string>(),b.at("x").get<double>(),b.at("y").get<double>()});
        }else{
            if(data.contains("separate")||data.contains("minimum_gap"))
                throw std::invalid_argument("Invalid 3D print setup.");
            row.bodies.push_back({data.at("body").get<std::string>()});
        }
        if(!data.at("plate").is_null())row.plate=data.at("plate").get<Placement>();
        data.at("filament").get_to(row.filament);data.at("color").get_to(row.color);
        data.at("supports").get_to(row.supports);
        const auto& simulations=data.at("simulations");
        if(!simulations.is_array())throw std::invalid_argument("Invalid 3D print setup.");
        for(const auto& item:simulations){
            PrintSimulation sim;
            item.at("id").get_to(sim.id);item.at("name").get_to(sim.name);
            read_print_preset(item,sim,extended);
            row.simulations.push_back(std::move(sim));
        }
        rows.push_back(std::move(row));
    }
    validate_print_studies(rows);
    return rows;
}
} // namespace zima::document
