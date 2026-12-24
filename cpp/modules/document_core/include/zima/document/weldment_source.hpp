#pragma once
#include <zima/document/engineering_metadata.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <nlohmann/json.hpp>
#include <set>
#include <algorithm>
#include <cmath>
#include <array>

namespace zima::document {
// Original native solids in the inserted feature's local frame. Keeping
// individual regions permits exact machining analysis after reopening.
struct StockRegion {
    std::string key,brep;
    MaterialData material;
    // Derived in Body-local coordinates at the last complete calculation.
    // An empty trimmed archive means the original region survives unchanged.
    double volume{};
    std::string trimmed;
    bool operator==(const StockRegion&) const = default;
};
struct StockJoint {
    std::string weld,first,second,deposit;
    std::vector<std::array<double,7>> spots; // centre, unit normal, radius
    std::vector<std::pair<unsigned,std::string>> patches;
    bool operator==(const StockJoint&) const = default;
};
struct WeldmentSource {
    std::string document_id,selection;
    bool assembly{};
    std::vector<StockRegion> regions;
    std::vector<StockJoint> joints;
    std::string result_key;
    bool operator==(const WeldmentSource&) const = default;
    void validate() const {
        const auto invalid=[] {throw std::invalid_argument("Invalid inserted stock definition.");};
        if(document_id.empty()||selection.empty()||regions.empty()||
           assembly!=!joints.empty()||(!assembly&&regions.size()!=1))invalid();
        std::set<std::string> keys,welds;
        for(const auto& r:regions)
            if(!std::isfinite(r.volume)||r.volume<0||r.key.empty()||r.brep.empty()||!keys.insert(r.key).second)invalid();
        for(const auto& j:joints){
            if(j.weld.empty()||!welds.insert(j.weld).second||j.first==j.second||
               !keys.contains(j.first)||!keys.contains(j.second)||
               (!j.deposit.empty()&&!keys.contains(j.deposit))||
               (!j.spots.empty()&&(!j.deposit.empty()||!j.patches.empty()))||
               (j.spots.empty()&&j.deposit.empty()&&j.patches.empty()))invalid();
            for(const auto& [side,brep]:j.patches)if(side>1||brep.empty())invalid();
            for(const auto& p:j.spots)
                if(!std::ranges::all_of(p,[](double v){return std::isfinite(v);})||p[6]<=0||
                   std::abs(p[3]*p[3]+p[4]*p[4]+p[5]*p[5]-1)>1.e-7)invalid();
        }
        if(assembly&&!welds.contains(selection))invalid();
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(StockJoint,weld,first,second,deposit,spots,patches)
inline void to_json(nlohmann::json& out,const StockRegion& r) {
    out={{"key",r.key},{"brep",r.brep},{"volume",r.volume},{"trimmed",r.trimmed},{"properties",r.material.properties},
         {"units",r.material.units},{"descriptions",r.material.descriptions}};
}
inline void from_json(const nlohmann::json& in,StockRegion& r) {
    in.at("volume").get_to(r.volume);in.at("trimmed").get_to(r.trimmed);
    in.at("key").get_to(r.key);in.at("brep").get_to(r.brep);
    in.at("properties").get_to(r.material.properties);in.at("units").get_to(r.material.units);
    in.at("descriptions").get_to(r.material.descriptions);
}
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(WeldmentSource,document_id,selection,assembly,regions,joints,result_key)
} // namespace zima::document
