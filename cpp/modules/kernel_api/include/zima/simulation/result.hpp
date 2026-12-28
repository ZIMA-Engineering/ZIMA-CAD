#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <cmath>
#include <set>
#include <span>
#include <tuple>

namespace zima::simulation {
// Snapshot adapters convert to world axes, metres, newtons and seconds.
// Study identity is distinct from the physical region it loads.
struct Source {
    std::string document,study,occurrence,source_document,body;
};
struct Wrench {
    kernel::Vec3 force_n{},moment_nm{},about_m{};
};
struct LoadResult {
    Source source;
    Wrench load;
};
enum class Status { Ok, Empty, Invalid, DuplicateRegion };
struct CombinedLoad {
    Wrench load;
    Status status;
};

inline CombinedLoad combine_loads(std::span<const LoadResult> inputs,kernel::Vec3 origin={}) {
    const auto valid=[](kernel::Vec3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);};
    if(inputs.empty())return {{},Status::Empty};
    std::set<std::tuple<std::string,std::string,std::string>> regions;
    Wrench total{{},{},origin};
    for(const auto& [id,load]:inputs) {
        const auto [f,m,p]=load;
        if(id.document.empty()||id.study.empty()||id.body.empty()||id.source_document.empty()||
           id.document!=inputs.front().source.document||!valid(f)||!valid(m)||!valid(p))
            return {{},Status::Invalid};
        if(!regions.emplace(id.occurrence,id.source_document,id.body).second)
            return {{},Status::DuplicateRegion};
        const auto x=p.x-origin.x,y=p.y-origin.y,z=p.z-origin.z;
        total.force_n.x+=f.x;total.force_n.y+=f.y;total.force_n.z+=f.z;
        total.moment_nm.x+=m.x+y*f.z-z*f.y;
        total.moment_nm.y+=m.y+z*f.x-x*f.z;
        total.moment_nm.z+=m.z+x*f.y-y*f.x;
    }
    if(!valid(total.force_n)||!valid(total.moment_nm))return {{},Status::Invalid};
    return {total,Status::Ok};
}
}
