#pragma once
#include <zima/workspace/sketch_truss.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <type_traits>

namespace zima::app::wire_results {
using namespace workspace::truss;
inline FrameResult solve_study(const Mesh& mesh,const Definition& d){
    if(d.frame||has_cables(d)||d.gravity.enabled)return solve_frame(mesh,d);
    std::vector<Condition> conditions;
    std::vector<Section> sections;
    for(const auto& j:d.joints)conditions.push_back({j.fixed,j.force_N});
    for(const auto& m:d.sections)sections.push_back({m.young_MPa,m.area_mm2,m.temperature});
    FrameResult result;
    static_cast<Result&>(result)=solve(mesh,sections,conditions);
    return result;
}

// A group is specified in newtons as the signed sum of force magnitudes.
// Preserve the proportions and directions of all authored nodal vectors.
struct ForceGroups {
    int axis{-1}; // -1 for a single group, otherwise global X, Y or Z
    double split_mm{};
    std::array<double,2> totals{};
    std::vector<unsigned> group;
    std::vector<Vector> unit;
    static std::optional<ForceGroups> make(const Mesh& mesh,const Definition& d,int axis){
        if(axis< -1||axis>2||mesh.nodes.size()!=d.joints.size())return {};
        const auto coordinate=[axis](Point p){return axis==0?p.x:axis==1?p.y:p.z;};
        ForceGroups g;
        g.axis=axis;
        double lo=0,hi=0;
        bool first=true;
        for(std::size_t i=0;i<mesh.nodes.size();++i)if(d.joints[i].force_N!=Vector{}){
            const auto v=coordinate(mesh.nodes[i]);
            lo=first?v:std::min(lo,v);
            hi=first?v:std::max(hi,v);
            first=false;
        }
        if(first||(axis>=0&&hi-lo<=tolerance_mm))return {};
        g.split_mm=std::midpoint(lo,hi);
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            const unsigned k=axis>=0&&coordinate(mesh.nodes[i])>g.split_mm;
            const auto& f=d.joints[i].force_N;
            g.group.push_back(k);
            g.unit.push_back(f);
            g.totals[k]+=std::hypot(f[0],f[1],f[2]);
        }
        if(!std::isfinite(g.totals[0]+g.totals[1])||!g.totals[0]||(axis>=0&&!g.totals[1]))return {};
        for(std::size_t i=0;i<g.unit.size();++i)
            for(auto& f:g.unit[i])f/=g.totals[g.group[i]];
        return g;
    }
    void apply(Definition& d,double a,double b)const{
        for(std::size_t i=0;i<unit.size();++i)
            for(int k=0;k<3;++k)d.joints[i].force_N[k]=unit[i][k]*(group[i]?b:a);
    }
};

// All bases use the same member order, hinge mask and arc subdivisions.
// Combine signed fields before evaluating norms, stress colours or labels.
class LoadResponses {
    FrameResult first_,current_;
    std::optional<FrameResult> second_,constant_;

    template<class T>
    static void combine(T& out,const T& a,const T* b,const T* c,double x,double y){
        if constexpr(std::is_same_v<T,double>){
            out=x*a+(b?y*(*b):0.)+(c?*c:0.);
        }else for(std::size_t i=0;i<a.size();++i)
            combine(out[i],a[i],b?&(*b)[i]:nullptr,c?&(*c)[i]:nullptr,x,y);
    }
public:
    LoadResponses(const Mesh& mesh,Definition d,const ForceGroups& g){
        if(has_cables(d))throw std::invalid_argument("Cable responses cannot be superposed");
        const bool constant=d.gravity.enabled||std::ranges::any_of(d.joints,[](const auto& j){return j.rotation.moment_Nmm!=Vector{};})||
            std::ranges::any_of(d.sections,[](const auto& m){return m.temperature.delta_K*m.temperature.expansion_per_K!=0.;});
        if(constant){
            g.apply(d,0.,0.);
            constant_=solve_study(mesh,d);
            d.gravity.enabled=false;
            for(auto& j:d.joints)j.rotation.moment_Nmm={};
            for(auto& m:d.sections)m.temperature.delta_K=0.;
        }
        g.apply(d,1.,0.);
        first_=solve_study(mesh,d);
        if(g.axis>=0){
            g.apply(d,0.,1.);
            second_=solve_study(mesh,d);
        }
        // Allocate matching storage once and reuse it on every seek.
        current_=first_;
        if(constant_)current_.weight=constant_->weight;
    }
    const FrameResult& evaluate(double a,double b){
        const auto field=[&](auto member){
            combine(current_.*member,first_.*member,second_?&((*second_).*member):nullptr,
                    constant_?&((*constant_).*member):nullptr,a,b);
        };
        field(&Result::displacement_mm);field(&Result::reaction_N);field(&Result::axial_N);
        field(&FrameResult::rotation_rad);field(&FrameResult::reaction_Nmm);field(&FrameResult::end_moment_Nmm);
        field(&FrameResult::arc_displacements);field(&FrameResult::arc_rotations);
        return current_;
    }
};
} // namespace zima::app::wire_results
