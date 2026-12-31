#pragma once
#include <zima/workspace/frame_layout.hpp>
#include <zima/assembly/frame_definition.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/stable_id.hpp>
#include <algorithm>
#include <cmath>

namespace zima::workspace::frame {
// A row addresses the first occurrence of an authored run, even after division.
enum class Activity { Active, Partial, Suppressed };
using Activities=std::map<std::string,Activity>;

// Restore edits by source and end identity, both in Properties and on
// explicit regeneration. Display row numbers are never used as bindings.
struct Draft {
    using SourceKey=std::pair<std::string,std::string>;
    assembly::FrameDefinition original;
    std::map<SourceKey,assembly::FramePosition> cached;
    std::map<std::vector<std::string>,double> gaps;
    std::map<std::vector<std::string>,std::string> extensions;
    std::map<std::vector<std::string>,bool> arc_mitres;
    std::vector<std::string> selected;
    std::map<Position,Settings> edits;
    std::map<Position,Position> pairs;
    std::map<Position,int> orientations;
    Settings defaults;
    std::optional<Layout> complete;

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
            if(n.corner_arc)arc_mitres[ids]=n.kind==Joint::Mitre;
            if(n.brace)gaps[supports(g,i,true)]=n.brace_gap_mm;
            if(n.kind==Joint::Mitre)extensions[ids]=n.extended?cached.at(key(g.lines[*n.extended])).occurrence:"";
        }
    }
    // Persisted cuts store the exact centre-line reach and slope before
    // display sampling. Remove the axial correction to identify a long end.
    // Check both original ends, even if a Sketch has moved or reversed.
    void restore_corner(const Layout& g,Node& node,const std::vector<std::string>& ids,
                        const std::map<SourceKey,const assembly::FramePosition*>& saved){
        if(node.corner_arc){
            if(auto it=arc_mitres.find(ids);it!=arc_mitres.end()){
                node.set_arc_mitre(it->second);
                return;
            }
            // Like a straight butt joint, recover the cut from the saved
            // end planes. Through arches have radial ends and a circular
            // post cut (zero slopes) or an explicit section cope.
            bool oblique=false;
            std::array<Point,2> points{};
            for(int j:{0,1}){
                const auto source=node.sources[j];
                const auto it=saved.find(key(g.lines[source]));
                if(it==saved.end())return;
                const auto& p=*it->second;
                if((p.arc.sweep!=0.)!=(source==*node.corner_arc))return;
                const int e=std::ranges::find(ids,p.occurrence+"/"+p.first_point)!=ids.end()?0:1;
                if(e&&std::ranges::find(ids,p.occurrence+"/"+p.last_point)==ids.end())return;
                if(p.profile_gap_mm[e])return;
                points[j]=e?p.last:p.first;
                oblique|=p.slope[e]!=0.;
            }
            const auto delta=kernel::dimension_sub(points[0],points[1]);
            if(oblique&&std::hypot(delta.x,delta.y,delta.z)<=truss::tolerance_mm)node.set_arc_mitre(true);
            return;
        }
        if(!can_extend(g,node))return;
        if(auto it=extensions.find(ids);it!=extensions.end()){
            for(auto i:node.sources)if(cached.at(key(g.lines[i])).occurrence==it->second)node.extended=i;
            return;
        }
        std::array<double,2> offsets{},half{};
        std::array<bool,2> square{},profiled{};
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
            square[j]=p.slope[end]==0.;
            profiled[j]=p.profile_gap_mm[end].has_value();
            half[j]=.5*Settings{{p.section,p.width,p.height},{},p.quarter_turn,0.,p.roll_degrees}.width();
        }
        const auto d=kernel::dimension_sub(ends[0],ends[1]);
        constexpr double tol=workspace::truss::tolerance_mm;
        if(std::hypot(d.x,d.y,d.z)>tol)return;
        // A dormant corner retains the cut of its suppressed member. The
        // other member may now have a square, free end at the same station.
        for(int j:{0,1}){
            const bool long_end=std::abs(offsets[j]-half[1-j])<=tol;
            // A section cope starts on the support axis before subtracting its outline.
            const bool short_end=profiled[1-j]?std::abs(offsets[1-j])<=tol:
                std::abs(offsets[1-j]+half[j]+node.gap_mm)<=tol;
            if((long_end&&short_end)||(!original.route&&
                ((long_end&&square[1-j]&&std::abs(offsets[1-j])<=tol)||
                 (short_end&&square[j]&&std::abs(offsets[j])<=tol))))node.extended=node.sources[j];
        }
    }
    void restore(Layout& g,const Activities& activity={}){
        complete.reset();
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
        restore_nodes(g);
        if(original.route||activity.empty())return;
        for(const auto& [id,state]:activity)if(state==Activity::Suppressed&&ids.contains(id))
            g.inactive.insert(ids.at(id).source);
        if(g.inactive.empty())return;
        // Retain the full joint solution for the Parts that stay on disk.
        // Only active neighbours get new end cuts. No second path split.
        if(!g.independent){
            complete=g;
            complete->inactive.clear();
        }
        classify_joints(g);
        restore_nodes(g);
    }
    void restore_nodes(Layout& g){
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
    std::vector<Member> solve_members(const Layout& g)const{
        auto result=solve(g,defaults,edits);
        if(complete){
            auto all=solve(*complete,defaults,edits);
            for(auto i:g.inactive)if(!all[i].manual)result[i]=std::move(all[i]);
        }
        return result;
    }
    assembly::FrameDefinition definition(const Layout& g,std::span<const Member> members,int& errors)const{
        assembly::FrameDefinition frame;
        frame.id=original.id;frame.sketches=selected;frame.route=original.route;frame.division=original.division;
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
        std::set<std::vector<std::string>> used;
        for(std::size_t i=0;i<g.nodes.size();++i){
            const auto& n=g.nodes[i];
            auto add=[&](const Layout& graph,const Node& node){
                if(node.kind==Joint::Free)return;
                if(!complete||used.insert(supports(graph,i)).second)
                    if(node.gap_mm>0)frame.gaps.push_back({supports(graph,i),node.gap_mm});
                if(node.brace&&(!complete||used.insert(supports(graph,i,true)).second))
                    if(node.brace_gap_mm>0)frame.gaps.push_back({supports(graph,i,true),node.brace_gap_mm});
            };
            add(g,n);
            if(complete)add(*complete,complete->nodes[i]);
        }
        return frame;
    }
};
} // namespace zima::workspace::frame
