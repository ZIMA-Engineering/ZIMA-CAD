#pragma once
#include <zima/document/part_document.hpp>

namespace zima::document {
struct VPulleyParameterValue {
    std::string key;
    double value{};
    DimensionQuantity quantity{DimensionQuantity::Length};
    bool writable{true};
};
inline std::vector<VPulleyParameterValue> v_pulley_parameter_values(const HistoryContainer& feature) {
    const auto& p=feature.mech_v_pulley;
    std::vector<VPulleyParameterValue> result{{"pulley_datum_diameter",p.datum_diameter},
        {"pulley_bore_diameter",p.bore_diameter},
        {"pulley_grooves",double(p.grooves),DimensionQuantity::Scalar}};
    // These dimensions remain defined even when the bore removes the root wall.
    // Retain every semantic slot of an unresolved definition for later repair.
    const auto& row=v_pulley_geometry::catalogue_row(p.profile);
    result.push_back({"pulley_outer_diameter",p.datum_diameter+2*row.height_above_datum,DimensionQuantity::Length,false});
    result.push_back({"pulley_width",(p.grooves-1)*row.spacing+2*row.edge_distance,DimensionQuantity::Length,false});
    result.push_back({"pulley_groove_angle",p.datum_diameter<=row.angle_transition_diameter?34.:38.,DimensionQuantity::Angle,false});
    return result;
}
inline void assign_v_pulley_parameter(HistoryContainer& feature,const std::string& key,double value) {
    if(feature.value_locks.contains(key))throw std::invalid_argument("The family dimension is locked.");
    if(!std::isfinite(value))throw std::invalid_argument("Invalid V-pulley parameters");
    auto next=feature.mech_v_pulley;
    if(key=="pulley_datum_diameter")next.datum_diameter=value;
    else if(key=="pulley_bore_diameter")next.bore_diameter=value;
    else if(key=="pulley_grooves") {
        if(value<1||value>1000||std::floor(value)!=value)
            throw std::invalid_argument("Groove count must be an integer from 1 to 1000");
        next.grooves=static_cast<unsigned>(value);
    }else throw std::invalid_argument("The family dimension is not editable.");
    validate_mech_v_pulley(next);feature.mech_v_pulley=std::move(next);
}
}
