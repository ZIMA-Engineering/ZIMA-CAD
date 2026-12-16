#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/metadata.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace zima::assembly {

inline ComponentPosition capture_position(const PartOccurrence& component,std::string name) {
    ComponentPosition position;
    position.name=std::move(name);
    position.placement=component.placement;
    for(const auto& row:component.placement_references)
        position.mates.emplace(row.id,PositionMateValue{row.mate_type,row.offset,row.flip});
    return position;
}

inline void validate_positions(const PartOccurrence& component) {
    if(component.positions.empty())return;
    if(component.derived_copy||component.source_kind==ComponentSourceKind::Pattern)
        throw std::invalid_argument("Edit derived component placement through Mirror or Pattern properties.");
    std::set<std::string> ids,names;
    for(const auto& item:component.positions) {
        document::validate_native_metadata_text(item.name);
        if(item.id.empty()||!ids.insert(item.id).second||item.mates.size()>3)
            throw std::invalid_argument("Invalid Assembly Container data");
        if(std::ranges::all_of(item.name,[](unsigned char c){return std::isspace(c);})||
           !names.insert(item.name).second)
            throw std::invalid_argument("Enter a unique position name.");
        const auto& p=item.placement;
        for(double x:{p.x,p.y,p.z,p.rotation_x,p.rotation_y,p.rotation_z})
            if(!std::isfinite(x))throw std::invalid_argument("Placement value must be finite.");
        for(const auto& [id,v]:item.mates)
            if(id.empty()||!std::isfinite(v.offset)||std::abs(v.offset)>1e9||
               (v.kind!=MateKind::PlaneCoincident&&v.kind!=MateKind::PlaneAngle&&v.offset!=0))
                throw std::invalid_argument("Invalid Assembly Container data");
    }
}

// Never change the support geometry, limits or locks on recall. The stored
// frame supplies free coordinates and the solver seed. Resolve the current
// supports through the ordinary component preview / Assembly calculation.
inline void recall_position(PartOccurrence& component,const std::string& id) {
    const auto item=std::ranges::find(component.positions,id,&ComponentPosition::id);
    if(item==component.positions.end())
        throw std::invalid_argument("The selected component position no longer exists.");
    const auto& p=item->placement;
    const auto& q=component.placement;
    const auto locked=[&](const char* key,double requested,double current){
        return component.value_locks.contains(key)&&std::abs(requested-current)>1e-8;
    };
    if(locked("placement:x",p.x,q.x)||locked("placement:y",p.y,q.y)||locked("placement:z",p.z,q.z)||
       locked("placement:rotation_x",p.rotation_x,q.rotation_x)||
       locked("placement:rotation_y",p.rotation_y,q.rotation_y)||
       locked("placement:rotation_z",p.rotation_z,q.rotation_z))
        throw std::invalid_argument("The position conflicts with a lock or travel limit.");
    if(item->mates.size()!=component.placement_references.size())
        throw std::invalid_argument("The component mates have changed. Update the saved position.");
    for(const auto& row:component.placement_references) {
        const auto match=item->mates.find(row.id);
        if(match==item->mates.end()||match->second.kind!=row.mate_type)
            throw std::invalid_argument("The component mates have changed. Update the saved position.");
        const auto& v=match->second;
        if((row.offset_locked&&row.offset!=v.offset)||(row.lower_limit&&v.offset<*row.lower_limit)||
           (row.upper_limit&&v.offset>*row.upper_limit))
            throw std::invalid_argument("The position conflicts with a lock or travel limit.");
    }
    component.placement=p;
    for(auto& row:component.placement_references) {
        const auto& v=item->mates.at(row.id);
        row.offset=v.offset;
        row.flip=v.flip;
    }
}

}
