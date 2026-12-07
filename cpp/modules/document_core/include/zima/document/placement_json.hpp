#pragma once
#include <zima/document/placement_types.hpp>
#include <nlohmann/json.hpp>
#include <cmath>

namespace zima::document {
inline void to_json(nlohmann::json& j,const ConstructionReference& v) {
    j={{"instance_path",v.instance_path},{"owner_id",v.owner_id},{"semantic_key",v.semantic_key},{"offset",v.offset},{"supports_offset",v.supports_offset},{"orientation_role",v.orientation_role},{"orientation_drives_rotation",v.orientation_drives_rotation},{"orientation_only",v.orientation_only},{"flip",v.flip},{"offset_locked",v.offset_locked},{"use_axis",v.use_axis},{"solution_branch",v.solution_branch},{"branch_sources",v.branch_sources}};
    j["use_angle"]=v.use_angle;
    if(v.external_source) {
        if(v.instance_path!=external_placement_instance_key(*v.external_source))
            throw std::invalid_argument("Invalid Feature definition.");
        j["external_source"]=serialize_external_placement_source(*v.external_source);
    }
    if(v.perpendicular_distance) {
        const auto& d=*v.perpendicular_distance;
        j["perpendicular_distance"]={{"tangent",d.tangent},{"direction",d.direction},{"plane_side",d.plane_side}};
        j["perpendicular_distance"]["last_nonzero_sign"]=d.last_nonzero_sign;
        if(d.plane_source)j["perpendicular_distance"]["plane_source"]=*d.plane_source;
    }
    if (v.station_mode!=PlacementStationMode::None)
        j["station_mode"]=v.station_mode==PlacementStationMode::Distance ? "distance" : "fraction";
}
inline void from_json(const nlohmann::json& j,ConstructionReference& v) {
    j.at("use_angle").get_to(v.use_angle);
    v.perpendicular_distance.reset();
    if(const auto i=j.find("perpendicular_distance");i!=j.end()) {
        PerpendicularDistance d;
        i->at("tangent").get_to(d.tangent);i->at("direction").get_to(d.direction);i->at("plane_side").get_to(d.plane_side);
        i->at("last_nonzero_sign").get_to(d.last_nonzero_sign);
        if(i->contains("plane_source"))d.plane_source=i->at("plane_source").get<std::array<std::string,3>>();
        double tt=0,nn=0,tn=0;
        for(unsigned k=0;k<3;++k){tt+=d.tangent[k]*d.tangent[k];nn+=d.direction[k]*d.direction[k];tn+=d.tangent[k]*d.direction[k];}
        if(!std::isfinite(tt)||!std::isfinite(nn)||!std::isfinite(tn)||std::abs(tt-1)>1e-8||
                std::abs(nn-1)>1e-8||std::abs(tn)>1e-8||(d.plane_side!=1&&d.plane_side!=-1)||
                (d.last_nonzero_sign!=1&&d.last_nonzero_sign!=-1))
            throw std::invalid_argument("Invalid perpendicular distance side");
        v.perpendicular_distance=d;
    }
    j.at("instance_path").get_to(v.instance_path);j.at("owner_id").get_to(v.owner_id);j.at("semantic_key").get_to(v.semantic_key);j.at("offset").get_to(v.offset);j.at("supports_offset").get_to(v.supports_offset);j.at("orientation_role").get_to(v.orientation_role);j.at("orientation_drives_rotation").get_to(v.orientation_drives_rotation);j.at("orientation_only").get_to(v.orientation_only);j.at("flip").get_to(v.flip);
    j.at("solution_branch").get_to(v.solution_branch);j.at("branch_sources").get_to(v.branch_sources);
    if(v.solution_branch < -1 || v.solution_branch > 1 || (v.solution_branch==0)!=v.branch_sources.empty())
        throw std::invalid_argument("Invalid placement solution branch");
    const auto station=j.value("station_mode",std::string{});
    if (!station.empty() && station!="distance" && station!="fraction")
        throw std::invalid_argument("Invalid path station mode");
    v.station_mode=station=="distance" ? PlacementStationMode::Distance :
        station=="fraction" ? PlacementStationMode::Fraction : PlacementStationMode::None;
    v.offset_locked=j.value("offset_locked",false);v.measured_offset.reset();v.use_axis=j.value("use_axis",false);
    v.external_source.reset();
    if(const auto source=j.find("external_source");source!=j.end()) {
        v.external_source=load_external_placement_source(*source);
        if(v.instance_path!=external_placement_instance_key(*v.external_source))
            throw std::invalid_argument("Invalid Feature definition.");
    }
}
inline void to_json(nlohmann::json& j,const Placement& v) {
    j={{"x",v.x},{"y",v.y},{"z",v.z},{"rotation_x",v.rotation_x},{"rotation_y",v.rotation_y},{"rotation_z",v.rotation_z},{"absolute_rotation_x",v.absolute_rotation_x},{"absolute_rotation_y",v.absolute_rotation_y},{"absolute_rotation_z",v.absolute_rotation_z},{"orientation_back",v.orientation_back},{"orientation_quarter_turns",v.orientation_quarter_turns},{"rotation_offset_x",v.rotation_offset_x},{"rotation_offset_y",v.rotation_offset_y},{"rotation_offset_z",v.rotation_offset_z},{"references",v.references},{"reference_valid",v.reference_valid},{"value_locks",v.value_locks}};
}
inline void from_json(const nlohmann::json& j,Placement& v) {
    j.at("x").get_to(v.x);j.at("y").get_to(v.y);j.at("z").get_to(v.z);j.at("rotation_x").get_to(v.rotation_x);j.at("rotation_y").get_to(v.rotation_y);j.at("rotation_z").get_to(v.rotation_z);j.at("absolute_rotation_x").get_to(v.absolute_rotation_x);j.at("absolute_rotation_y").get_to(v.absolute_rotation_y);j.at("absolute_rotation_z").get_to(v.absolute_rotation_z);j.at("orientation_back").get_to(v.orientation_back);j.at("orientation_quarter_turns").get_to(v.orientation_quarter_turns);j.at("rotation_offset_x").get_to(v.rotation_offset_x);j.at("rotation_offset_y").get_to(v.rotation_offset_y);j.at("rotation_offset_z").get_to(v.rotation_offset_z);j.at("references").get_to(v.references);j.at("reference_valid").get_to(v.reference_valid);
    v.value_locks=j.value("value_locks",std::set<std::string>{});
}
} // namespace zima::document
