#pragma once
#include <zima/cam/press_brake.hpp>
#include <zima/document/press_brake_study.hpp>
#include <zima/kernel/stable_id.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace zima::workspace::brake_station {
using namespace cam::brake;
using Tools=std::vector<document::BrakeTool>;

// One nominal tool follows the workpiece. A segmented station preserves
// actual lengths and placements across changes of the selected workpiece.
inline bool segmented(const Tools& tools){
    return tools.size()>1||(!tools.empty()&&!tools.front().variant.empty());
}
inline void fit(document::BrakeTool& tool,double span){
    tool.start_mm=-.5*span;
    tool.length_mm=span;
}
inline void fit(document::BrakeStation& s,double span,bool prototype){
    if(!segmented(s.punches))fit(s.punches.front(),span);
    fit(s.dies.front(),prototype&&!s.dies.front().source.starts_with("body:")?prototype_width_mm:span);
}
inline std::optional<PunchLayout> read(const Tools& tools){
    PunchLayout result;
    if(!segmented(tools))return result;
    double end=tools.front().start_mm;
    for(const auto& tool:tools){
        if(tool.reverse||tool.source!="slim-punch")return {};
        std::size_t n=0;
        while(n<punch_stock.size()&&(tool.variant!=punch_stock[n].type||
              tool.length_mm!=punch_stock[n].length_mm||
              std::ranges::find(result.stock,n)!=result.stock.end()))++n;
        if(n==punch_stock.size())return {};
        const auto gap=tool.start_mm-end;
        if(std::abs(gap)>1.e-8){
            if(gap<0.||result.split)return {};
            result.split=result.stock.size();
            result.gap_mm=gap;
        }
        result.stock.push_back(n);
        end=tool.start_mm+tool.length_mm;
    }
    if(!result.valid()||std::abs(tools.front().start_mm+end)>1.e-7)return {};
    return result;
}
inline void arrange(Tools& tools,const PunchLayout& layout,double width){
    if(layout.stock.empty()){
        tools.resize(1);
        tools[0].variant.clear();
        fit(tools[0],width);
        return;
    }
    if(!layout.valid())throw std::invalid_argument("Invalid press brake setup.");
    Tools out;
    double start=-.5*layout.span();
    for(std::size_t n=0;n<layout.stock.size();++n){
        if(n==layout.split)start+=layout.gap_mm;
        const auto& item=punch_stock[layout.stock[n]];
        const auto existing=std::ranges::find_if(tools,[&](const auto& tool){
            return tool.variant==item.type&&tool.length_mm==item.length_mm&&
                std::ranges::find(out,tool.id,&document::BrakeTool::id)==out.end();
        });
        out.push_back({existing==tools.end()?kernel::make_stable_id():existing->id,
                       "slim-punch",item.type,start,item.length_mm,false});
        start+=item.length_mm;
    }
    tools=std::move(out);
}
inline Setup setup(const document::BrakeStation& s){
    return {s.punches.front().id,s.dies.front().id,s.support_span_mm,s.shoulder_mm,s.nose_mm,s.lift_mm,
            s.dies.front().source.starts_with("body:")?0.:s.dies.front().length_mm,
            s.punches.back().start_mm+s.punches.back().length_mm-s.punches.front().start_mm};
}
}
