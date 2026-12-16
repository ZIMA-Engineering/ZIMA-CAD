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
    position.references=component.placement_references;
    return position;
}

inline void validate_positions(const PartOccurrence& component) {
    if(!component.active_position_id.empty()&&
       std::ranges::find(component.positions,component.active_position_id,&ComponentPosition::id)==component.positions.end())
        throw std::invalid_argument("The selected component position no longer exists.");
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
        std::set<std::string> rows;
        if(item.references.size()>3||(!item.mates.empty()&&!item.references.empty()))
            throw std::invalid_argument("Invalid Assembly Container data");
        for(const auto& r:item.references) {
            if(r.id.empty()||!rows.insert(r.id).second||!std::isfinite(r.offset)||
               (r.lower_limit&&(!std::isfinite(*r.lower_limit)||r.offset<*r.lower_limit))||
               (r.upper_limit&&(!std::isfinite(*r.upper_limit)||r.offset>*r.upper_limit))||
               r.component_reference.owner_id.empty()||r.component_reference.semantic_key.empty()||
               r.target_reference.owner_id.empty()||r.target_reference.semantic_key.empty())
                throw std::invalid_argument("Invalid Assembly Container data");
        }
        const auto& p=item.placement;
        for(double x:{p.x,p.y,p.z,p.rotation_x,p.rotation_y,p.rotation_z})
            if(!std::isfinite(x))throw std::invalid_argument("Placement value must be finite.");
        for(const auto& [id,v]:item.mates)
            if(id.empty()||!std::isfinite(v.offset)||std::abs(v.offset)>1e9||
               (v.kind!=MateKind::PlaneCoincident&&v.kind!=MateKind::PlaneAngle&&v.offset!=0))
                throw std::invalid_argument("Invalid Assembly Container data");
    }
}

// Rebuild old presets while the original rows are still available. Keep
// orphaned legacy values for repair instead of silently rebinding by index.
inline void expand_legacy_position(ComponentPosition& item,const PartOccurrence& owner) {
    if(item.mates.empty()||item.mates.size()!=owner.placement_references.size())return;
    auto rows=owner.placement_references;
    for(auto& row:rows) {
        const auto m=item.mates.find(row.id);
        if(m==item.mates.end()||m->second.kind!=row.mate_type)return;
        row.offset=m->second.offset;
        row.flip=m->second.flip;
        if((row.lower_limit&&row.offset<*row.lower_limit)||(row.upper_limit&&row.offset>*row.upper_limit))return;
    }
    item.references=std::move(rows);
    item.mates.clear();
}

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
    if(!item->mates.empty())
        throw std::invalid_argument("The component mates have changed. Update the saved position.");
    for(const auto& row:component.placement_references) {
        const auto match=std::ranges::find(item->references,row.id,&ComponentPlacementReference::id);
        if(match==item->references.end()||row.mate_type!=match->mate_type||
           row.component_reference!=match->component_reference||row.target_reference!=match->target_reference) {
            if(!row.offset_locked)continue;
        } else if((!row.offset_locked||row.offset==match->offset)&&
                  (!row.lower_limit||match->offset>=*row.lower_limit)&&
                  (!row.upper_limit||match->offset<=*row.upper_limit))continue;
        throw std::invalid_argument("The position conflicts with a lock or travel limit.");
    }
    component.placement=p;
    component.placement_references=item->references;
    component.active_position_id=id;
}

}
