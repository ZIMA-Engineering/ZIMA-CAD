#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <algorithm>
#include <set>
#include <stdexcept>

namespace zima::assembly {
// Dialog rows are local occurrences or whole frames. Expand once for the
// existing calculation, dependency, drawing and exact occurrence paths.
inline const FrameDefinition* source_frame(const AssemblyDocument& doc,const std::string& id) {
    auto it=std::ranges::find(doc.frames,id,&FrameDefinition::id);
    return it==doc.frames.end()?nullptr:&*it;
}

inline std::vector<std::string> expand_frame_sources(const AssemblyDocument& doc,
        const std::vector<std::string>& rows) {
    std::vector<std::string> sources;
    std::set<std::string> unique;
    const auto append=[&](const std::string& id) {
        if(id.empty()||!unique.insert(id).second||!doc.find_occurrence(id))
            throw std::invalid_argument("Select an available source before this copy in its owning document.");
        sources.push_back(id);
    };
    for(const auto& row:rows) {
        if(const auto* frame=source_frame(doc,row)) {
            if(doc.find_occurrence(row)||frame->positions.empty()||frame->unresolved)
                throw std::invalid_argument("Frame source changed.");
            for(const auto& member:frame->positions)append(member.occurrence);
        } else append(row);
    }
    return sources;
}

inline bool follows_frame(const AssemblyDocument& doc,const std::vector<std::string>& rows) {
    return std::ranges::any_of(rows,[&](const auto& row){return source_frame(doc,row)!=nullptr;});
}

inline void dissolve_frame_sources(AssemblyDocument& doc,const FrameDefinition& frame) {
    for(auto it=doc.frame_copy_sources.begin();it!=doc.frame_copy_sources.end();) {
        auto& rows=it->second;
        auto found=std::ranges::find(rows,frame.id);
        if(found==rows.end()){++it;continue;}
        const auto index=found-rows.begin();
        rows.erase(found);
        std::vector<std::string> released;
        for(const auto& p:frame.positions)released.push_back(p.occurrence);
        rows.insert(rows.begin()+index,released.begin(),released.end());
        if(!follows_frame(doc,rows))it=doc.frame_copy_sources.erase(it);
        else ++it;
    }
}

// Insert newly generated profiles before the first copy that uses them.
// Existing history entries retain their relative order.
inline bool refresh_frame_sources(AssemblyDocument& doc,const std::string& frame_id,
        const std::set<std::string>& added) {
    bool affected=false;
    for(const auto& [id,rows]:doc.frame_copy_sources) {
        if(std::ranges::find(rows,frame_id)==rows.end())continue;
        auto* copy=doc.find_occurrence(id);
        if(!copy||!copy->derived_copy)throw std::invalid_argument("Frame source changed.");
        copy->derived_copy->source_ids=expand_frame_sources(doc,rows);
        affected=true;
    }
    if(affected&&!added.empty()) {
        auto& order=doc.history_order;
        const auto first=std::ranges::find_if(order,[&](const auto& entry) {
            const auto it=doc.frame_copy_sources.find(entry.id);
            return it!=doc.frame_copy_sources.end()&&std::ranges::find(it->second,frame_id)!=it->second.end();
        });
        if(first==order.end())throw std::invalid_argument("Frame source changed.");
        std::stable_partition(first,order.end(),[&](const auto& entry){return added.contains(entry.id);});
        doc.synchronize_history();
    }
    return affected;
}
} // namespace zima::assembly
