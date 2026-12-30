#pragma once
#include <zima/workspace/routing.hpp>
#include <zima/document/catalogue.hpp>

namespace zima::workspace::frame {
// Catalogue steps apply to ordered stock, not to the location of a saw cut.
// Read the selected Family row before interpreting guarded length limits.
inline StockLimits frame_stock_limits(const document::PartDocument& part,const Section& section){
    auto limits=stock_limits(part,section,{});
    std::map<std::string,std::string> values;
    if(section.tube()){
        const auto table=document::parse_family_table(part.family_table);
        const auto row=std::ranges::find(table.instances,section.stock.substr(section.stock.find(' ')+1),&document::FamilyInstance::name);
        if(row==table.instances.end())infeasible_stock();
        values=row->values;
    }
    const auto unit=document::length_unit_mm(part.document_units.at("Length"));
    for(const auto& input:document::catalogue_inputs(part.relations,values)){
        if(input.name!="L"||input.angle)continue;
        if(input.minimum&&!input.minimum_exclusive)limits.minimum=std::max(limits.minimum,*input.minimum*unit);
        if(input.maximum&&!input.maximum_exclusive)limits.maximum=std::min(limits.maximum,*input.maximum*unit);
        if(!input.choices.empty())limits.maximum=std::min(limits.maximum,*std::ranges::max_element(input.choices)*unit);
        if(input.maximum_exclusive||input.minimum_exclusive)infeasible_stock();
    }
    return limits;
}

inline double first_stock_station(const Member& m){
    using namespace kernel;
    if(m.bend_radius_mm)return -m.arc_blank_reach(0);
    // solve() includes the exact extrema of straight cuts in the outline.
    if(m.outline.empty())infeasible_stock();
    double station=std::numeric_limits<double>::infinity();
    for(const auto p:m.outline)
        station=std::min(station,dimension_dot(dimension_sub(p,m.midpoint),m.tangent));
    return station;
}

inline Point stock_axis_point(const Member& m,double station){
    using namespace kernel;
    if(!m.bend_radius_mm)return dimension_add(m.midpoint,dimension_scale(m.tangent,station));
    const auto r=m.bend_radius_mm,angle=station/r,s=std::sin(.5*angle);
    return dimension_add(m.midpoint,dimension_add(dimension_scale(m.tangent,r*std::sin(angle)),
        dimension_scale(m.transverse,2.*r*s*s)));
}

// Both new ends are radial. At a retained mitre, its equation is still
// expressed relative to the original end tangent, now at a new station.
inline Member arc_stock_piece(const Member& m,double start,double finish,bool first,bool last){
    using namespace kernel;
    const auto mid=std::midpoint(start,finish),half=(finish-start)*.5;
    const auto angle=mid/m.bend_radius_mm,c=std::cos(angle),s=std::sin(angle);
    Member piece=m;
    piece.outline.clear();
    piece.midpoint=stock_axis_point(m,mid);
    piece.tangent=dimension_add(dimension_scale(m.tangent,c),dimension_scale(m.transverse,s));
    piece.transverse=dimension_add(dimension_scale(m.transverse,c),dimension_scale(m.tangent,-s));
    piece.reach_mm={half,half};
    piece.endpoint_reach_mm=half;
    for(int e:{0,1}){
        if(e?last:first){
            if(m.arc_mitre[e])piece.endpoint_reach_mm=m.endpoint_reach_mm+(e?-mid:mid);
        }else{
            piece.arc_mitre[e].reset();
            piece.settings.correction_mm[e]=piece.slope[e]=0.;
            piece.settings.profile_gap_mm[e].reset();
        }
        for(const auto y:{-.5*m.settings.width(),.5*m.settings.width()})
            if(!(piece.arc_reach(e,y)>truss::tolerance_mm))infeasible_stock();
    }
    return piece;
}

inline RoutePlan divide_frame(assembly::FrameDefinition input,std::span<const Member> members,
        const assembly::FrameDefinition* previous,const std::function<StockLimits(const Section&)>& limits){
    using namespace kernel;
    if(!input.division||input.route||members.size()!=input.positions.size())infeasible_stock();
    RoutePlan plan;
    plan.frame=std::move(input);
    auto& frame=plan.frame;
    auto& runs=frame.division->runs;
    runs=std::move(frame.positions);
    frame.positions.clear();
    std::map<Draft::SourceKey,const assembly::FramePosition*> old;
    if(previous)for(const auto& p:previous->positions)old.emplace(Draft::SourceKey{p.sketch,p.segment},&p);
    std::map<std::string,std::vector<std::size_t>> masters;
    for(std::size_t i=0;i<runs.size();++i){
        const auto& run=runs[i];
        const auto& m=members[i];
        if(m.spline||m.manual)infeasible_stock();
        const auto bounds=limits(m.settings.section);
        const auto sizes=stock_lengths(m.blank_mm(),bounds,truss::tolerance_mm,frame.division->equal);
        const auto* donor=run.master.empty()?nullptr:&masters.at(run.master);
        if(donor&&donor->size()!=sizes.size())infeasible_stock();
        double station=first_stock_station(m);
        double start=-m.reach_mm[0];
        for(std::size_t j=0;j<sizes.size();++j){
            const bool first=j==0,last=j+1==sizes.size();
            station+=sizes[j];
            const double finish=last?m.reach_mm[1]:station;
            auto p=run;
            auto piece=sizes.size()==1?m:m.bend_radius_mm?arc_stock_piece(m,start,finish,first,last):
                stock_piece(m,start,finish,first,last);
            if(sizes.size()>1){
                if(!(finish-start>truss::tolerance_mm))infeasible_stock();
                p.segment=assembly::FrameDivision::segment(run,j);
                if(!first){
                    const auto it=old.find({p.sketch,p.segment});
                    p.occurrence=it==old.end()?make_stable_id():it->second->occurrence;
                    p.source_stamp=it==old.end()?std::string{}:it->second->source_stamp;
                    p.first_point=run.occurrence+"/station/"+std::to_string(j);
                }
                if(!last)p.last_point=run.occurrence+"/station/"+std::to_string(j+1);
                p.first=stock_axis_point(m,start);
                p.last=stock_axis_point(m,finish);
                if(m.bend_radius_mm){
                    p.arc.center=dimension_add(m.midpoint,dimension_scale(m.transverse,m.bend_radius_mm));
                    p.arc.sweep=std::copysign((finish-start)/m.bend_radius_mm,run.arc.sweep);
                }
                p.corrections=piece.settings.correction_mm;
                p.profile_gap_mm=piece.settings.profile_gap_mm;
                p.reach=piece.reach_mm;p.slope=piece.slope;
                if(donor){
                    const auto fit=run.copy_orientation?Match::from_orientation(run.copy_orientation):Match{};
                    const auto index=donor->at(fit.reverse_ends?sizes.size()-1-j:j);
                    if(!match(plan.pieces[index],piece,p.copy_orientation))infeasible_stock();
                    p.master=frame.positions[index].occurrence;
                }
            }
            piece.position.source=frame.positions.size();
            if(!donor)masters[run.occurrence].push_back(piece.position.source);
            frame.positions.push_back(std::move(p));
            plan.pieces.push_back(std::move(piece));
            start=finish;
        }
    }
    return plan;
}
} // namespace zima::workspace::frame
