#pragma once
#include <zima/workspace/frame_layout.hpp>
#include <zima/assembly/frame_definition.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/stable_id.hpp>
#include <algorithm>
#include <cmath>

namespace zima::workspace::frame {
// Restore edits by source and end identity, both in Properties and on
// explicit regeneration. Display row numbers are never used as bindings.
struct Draft {
    using SourceKey=std::pair<std::string,std::string>;
    assembly::FrameDefinition original;
    std::map<SourceKey,assembly::FramePosition> cached;
    std::map<std::vector<std::string>,double> gaps;
    std::map<std::vector<std::string>,std::string> extensions;
    std::vector<std::string> selected;
    std::map<Position,Settings> edits;
    std::map<Position,Position> pairs;
    std::map<Position,int> orientations;
    Settings defaults;

    explicit Draft(assembly::FrameDefinition saved):original(std::move(saved)),selected(original.sketches){
        for(const auto& p:original.positions)cached.emplace(SourceKey{p.sketch,p.segment},p);
        for(const auto& g:original.gaps)gaps[g.supports]=g.distance;
        if(!original.positions.empty()){
            const auto& p=original.positions.front();
            defaults.section={p.section,p.width,p.height};
            defaults.quarter_turn=p.quarter_turn;
        }
    }
    static SourceKey key(const Line& l){return {l.source.sketch,l.source.segment};}
    std::vector<std::string> supports(const Layout& g,std::size_t node,bool include_brace=false) const{
        std::vector<std::string> ids;
        for(auto i:g.nodes[node].sources){
            if(!include_brace&&g.nodes[node].brace==i)continue;
            const auto& p=cached.at(key(g.lines[i]));
            const auto& stops=g.stations[i];
            ids.push_back(p.occurrence+"/"+(stops.front()==node?p.first_point:stops.back()==node?p.last_point:"through"));
        }
        std::ranges::sort(ids);
        return ids;
    }
    void remember(const Layout& g){
        for(std::size_t i=0;i<g.lines.size();++i){
            auto& p=cached.at(key(g.lines[i]));
            const Position pos{i,g.stations[i].front(),g.stations[i].back()};
            const auto& s=edits.contains(pos)?edits.at(pos):defaults;
            p.section=s.section.stock;p.width=s.section.width_mm;p.height=s.section.height_mm;
            p.height_offset_mm=s.height_offset_mm;
            p.quarter_turn=s.quarter_turn;p.corrections=s.correction_mm;
            p.roll_degrees=s.roll_degrees;p.profile_gap_mm=s.profile_gap_mm;
            p.copy_orientation=pairs.contains(pos)&&orientations.contains(pos)?orientations.at(pos):0;
            p.master=pairs.contains(pos)?cached.at(key(g.lines.at(pairs.at(pos).source))).occurrence:"";
        }
        for(std::size_t i=0;i<g.nodes.size();++i)if(g.nodes[i].kind!=Joint::Free){
            const auto ids=supports(g,i);
            const auto& n=g.nodes[i];
            gaps[ids]=n.gap_mm;
            if(n.brace)gaps[supports(g,i,true)]=n.brace_gap_mm;
            if(n.kind==Joint::Mitre)extensions[ids]=n.extended?cached.at(key(g.lines[*n.extended])).occurrence:"";
        }
    }
    // Persisted cuts store the exact centre-line reach and slope before
    // display sampling. Remove the axial correction to identify a long end.
    // Check both original ends, even if a Sketch has moved or reversed.
    void restore_corner(const Layout& g,Node& node,const std::vector<std::string>& ids,
                        const std::map<SourceKey,const assembly::FramePosition*>& saved){
        if(!can_extend(g,node))return;
        if(auto it=extensions.find(ids);it!=extensions.end()){
            for(auto i:node.sources)if(cached.at(key(g.lines[i])).occurrence==it->second)node.extended=i;
            return;
        }
        std::array<double,2> offsets{},half{};
        std::array<Point,2> ends{};
        for(int j:{0,1}){
            const auto it=saved.find(key(g.lines[node.sources[j]]));
            if(it==saved.end())return;
            const auto& p=*it->second;
            const int end=std::ranges::find(ids,p.occurrence+"/"+p.first_point)!=ids.end()?0:1;
            if(end&&std::ranges::find(ids,p.occurrence+"/"+p.last_point)==ids.end())return;
            ends[j]=end?p.last:p.first;
            const auto v=kernel::dimension_sub(p.last,p.first);
            const auto h=.5*std::hypot(v.x,v.y,v.z);
            offsets[j]=(p.reach[end]-p.corrections[end]-h)/std::hypot(1.,p.slope[end]);
            half[j]=.5*Settings{{p.section,p.width,p.height},{},p.quarter_turn,0.,p.roll_degrees}.width();
        }
        const auto d=kernel::dimension_sub(ends[0],ends[1]);
        constexpr double tol=workspace::truss::tolerance_mm;
        if(std::hypot(d.x,d.y,d.z)>tol)return;
        for(int j:{0,1})if(std::abs(offsets[j]-half[1-j])<=tol&&
                std::abs(offsets[1-j]+half[j]+node.gap_mm)<=tol)node.extended=node.sources[j];
    }
    void restore(Layout& g){
        orientations.clear();
        std::map<std::string,Position> ids;
        for(std::size_t i=0;i<g.lines.size();++i){
            const auto& l=g.lines[i];
            auto& p=cached[key(l)];
            const Position pos{i,g.stations[i].front(),g.stations[i].back()};
            if(p.occurrence.empty())p.occurrence=kernel::make_stable_id();
            if(p.first_point==l.second_point&&p.last_point==l.first_point&&!p.first_point.empty()){
                std::swap(p.corrections[0],p.corrections[1]);
                std::swap(p.profile_gap_mm[0],p.profile_gap_mm[1]);
            }
            p.sketch=l.source.sketch;p.segment=l.source.segment;
            p.first_point=l.first_point;p.last_point=l.second_point;
            p.first=l.a;p.last=l.b;p.arc={l.arc.center,l.arc.normal,l.arc.sweep};
            if(!p.section.empty())edits[pos]={{p.section,p.width,p.height},p.corrections,p.quarter_turn,p.height_offset_mm,p.roll_degrees,p.profile_gap_mm};
            if(p.copy_orientation)orientations[pos]=p.copy_orientation;
            if(!p.master.empty()&&ids.contains(p.master))pairs[pos]=ids.at(p.master);
            ids.emplace(p.occurrence,pos);
        }
        std::map<SourceKey,const assembly::FramePosition*> saved;
        for(const auto& p:original.positions)saved[{p.sketch,p.segment}]=&p;
        for(std::size_t i=0;i<g.nodes.size();++i)if(g.nodes[i].kind!=Joint::Free){
            const auto support=supports(g,i);
            const auto it=gaps.find(support);
            if(it!=gaps.end())g.nodes[i].gap_mm=it->second;
            if(g.nodes[i].brace){
                const auto tip=gaps.find(supports(g,i,true));
                if(tip!=gaps.end())g.nodes[i].brace_gap_mm=tip->second;
            }
            restore_corner(g,g.nodes[i],support,saved);
        }
    }
    assembly::FrameDefinition definition(const Layout& g,std::span<const Member> members,int& errors)const{
        assembly::FrameDefinition frame;
        frame.id=original.id;frame.sketches=selected;
        for(const auto& m:members){
            const auto pos=m.position;
            auto p=cached.at(key(g.lines[pos.source]));
            // The authored solution stays local to the node. An explicit copy
            // only replaces the material at this site, even when its cuts differ.
            if(pairs.contains(pos)){
                const auto& master=pairs.at(pos);
                if(pairs.contains(master)||(!p.copy_orientation&&!match(members[master.source],m)))++errors;
            }else if(m.manual)++errors;
            p.reach=m.reach_mm;p.slope=m.slope;
            frame.positions.push_back(std::move(p));
        }
        for(std::size_t i=0;i<g.nodes.size();++i){
            const auto& n=g.nodes[i];
            if(n.gap_mm>0)frame.gaps.push_back({supports(g,i),n.gap_mm});
            if(n.brace&&n.brace_gap_mm>0)frame.gaps.push_back({supports(g,i,true),n.brace_gap_mm});
        }
        return frame;
    }
};
} // namespace zima::workspace::frame
