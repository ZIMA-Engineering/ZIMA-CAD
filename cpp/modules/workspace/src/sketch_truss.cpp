#include <zima/workspace/sketch_truss.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>

namespace zima::workspace::truss {
namespace {
Point sub(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Point scale(Point a,double t){return {a.x*t,a.y*t,a.z*t};}
Point interpolate(const Line& line,double t){
    return {std::lerp(line.a.x,line.b.x,t),std::lerp(line.a.y,line.b.y,t),std::lerp(line.a.z,line.b.z,t)};
}
double dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Point cross(Point a,Point b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
double length(Point a){return std::hypot(a.x,a.y,a.z);}
void require(bool ok){if(!ok)throw std::invalid_argument("Invalid truss input");}
struct Cuts {
    const Line& line;
    Point direction;
    double size;
    std::vector<double> stops{0.,1.};
    explicit Cuts(const Line& l):line(l),direction(sub(l.b,l.a)),size(length(direction)) {
        require(std::isfinite(size)&&size>tolerance_mm);
    }
    void cut_at(Point p){
        const double t=std::clamp(dot(sub(p,line.a),direction)/(size*size),0.,1.);
        if(t>0. && t<1. && length(sub(p,interpolate(line,t)))<=tolerance_mm)stops.push_back(t);
    }
};
void intersect(Cuts& u,Cuts& v,bool join) {
    const auto offset=sub(v.line.a,u.line.a);
    const auto n=cross(u.direction,v.direction);
    const double n2=dot(n,n);
    const auto close_to_u=[&](Point p){return length(cross(sub(p,u.line.a),u.direction))<=tolerance_mm*u.size;};
    if(close_to_u(v.line.a)&&close_to_u(v.line.b)) {
        const double a=dot(offset,u.direction)/u.size;
        const double b=dot(sub(v.line.b,u.line.a),u.direction)/u.size;
        if(std::min(u.size,std::max(a,b))-std::max(0.,std::min(a,b))>tolerance_mm)
            throw std::invalid_argument("Overlapping truss segments");
    }
    u.cut_at(v.line.a);u.cut_at(v.line.b);v.cut_at(u.line.a);v.cut_at(u.line.b);
    if(!join || n2==0.)return;
    const auto t=dot(cross(offset,v.direction),n)/n2;
    const auto s=dot(cross(offset,u.direction),n)/n2;
    if(t>0.&&t<1.&&s>0.&&s<1.&&length(sub(interpolate(u.line,t),interpolate(v.line,s)))<=tolerance_mm){
        u.stops.push_back(t);v.stops.push_back(s);
    }
}
}
Mesh split(std::span<const Line> lines,bool join) {
    require(!lines.empty());
    std::vector<Cuts> cuts;
    std::set<Source> ids;
    for(const auto& l:lines){
        require(!l.source.segment.empty() && ids.insert(l.source).second);
        cuts.emplace_back(l);
    }
    // Broad phase in X. Full 3D distance is mandatory even in a planar study.
    std::vector<std::size_t> order(lines.size());std::iota(order.begin(),order.end(),0);
    const auto low=[&](auto i){return std::min(lines[i].a.x,lines[i].b.x);};
    std::ranges::stable_sort(order,{},low);
    const auto apart=[](double a,double b,double c,double d) {
        return std::max(a,b)+tolerance_mm<std::min(c,d)||std::max(c,d)+tolerance_mm<std::min(a,b);
    };
    for(std::size_t i=0;i<order.size();++i){
        const auto& a=lines[order[i]];
        for(auto j=i+1;j<order.size()&&low(order[j])<=std::max(a.a.x,a.b.x)+tolerance_mm;++j){
            const auto& b=lines[order[j]];
            if(apart(a.a.y,a.b.y,b.a.y,b.b.y)||apart(a.a.z,a.b.z,b.a.z,b.b.z))continue;
            intersect(cuts[order[i]],cuts[order[j]],join);
        }
    }
    Mesh mesh;
    std::multimap<double,std::size_t> index;
    const auto node=[&](Point p){
        auto match=mesh.nodes.size();
        for(auto it=index.lower_bound(p.x-tolerance_mm);it!=index.end()&&it->first<=p.x+tolerance_mm;++it)
            if(length(sub(mesh.nodes[it->second],p))<=tolerance_mm){
                require(match==mesh.nodes.size()); // Ambiguous tolerance chain.
                match=it->second;
            }
        if(match==mesh.nodes.size()){index.emplace(p.x,match);mesh.nodes.push_back(p);}
        return match;
    };
    std::set<std::pair<std::size_t,std::size_t>> edges;
    for(auto& c:cuts){
        std::ranges::sort(c.stops);
        auto a=node(c.line.a);
        double start=0.;
        for(auto t:c.stops){
            if(t<1. && ((t-start)*c.size<=tolerance_mm || (1.-t)*c.size<=tolerance_mm))continue;
            const auto b=node(interpolate(c.line,t));
            require(a!=b&&edges.emplace(std::min(a,b),std::max(a,b)).second);
            mesh.members.push_back({c.line.source,a,b,start,t});
            a=b;start=t;
        }
    }
    return mesh;
}

// Pin-jointed members in N and mm. Eliminate fixed DOFs exactly. Sparse
// symmetric elimination checks every pivot, including unloaded mechanisms.
Result solve(const Mesh& mesh,std::span<const Section> sections,std::span<const Condition> conditions) {
    const auto count=mesh.nodes.size();
    require(count>0 && !mesh.members.empty() && sections.size()==mesh.members.size() && conditions.size()==count);
    Result result;result.displacement_mm.resize(count);result.reaction_N.resize(count);
    std::vector<std::size_t> free;
    std::vector<std::map<std::size_t,double>> matrix(count*3);
    std::vector<double> rhs(count*3);
    double max_force=0.;
    for(std::size_t i=0;i<rhs.size();++i) {
        const auto& c=conditions[i/3];
        rhs[i]=c.force_N[i%3];require(std::isfinite(rhs[i]));
        max_force=std::max(max_force,std::abs(rhs[i]));
        if(!c.fixed[i%3])free.push_back(i);
        result.reaction_N[i/3][i%3]=-rhs[i];
    }
    const auto elements=[&](auto visit){
        for(std::size_t i=0;i<mesh.members.size();++i){
            const auto& m=mesh.members[i];
            require(m.a<count&&m.b<count);
            const auto d=sub(mesh.nodes[m.b],mesh.nodes[m.a]);
            const auto size=length(d);
            const auto k=sections[i].young_MPa*sections[i].area_mm2/size;
            require(size>tolerance_mm&&sections[i].young_MPa>0.&&k>0.&&std::isfinite(k));
            const auto unit=scale(d,1./size);
            visit(m,Vector{unit.x,unit.y,unit.z},k);
        }
    };
    elements([&](const Member& m,Vector axis,double k){
        for(auto a:{m.a,m.b})for(auto b:{m.a,m.b})
            for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
                if(conditions[a].fixed[i]||conditions[b].fixed[j]||3*a+i>3*b+j)continue;
                const auto entry=(a==b?k:-k)*axis[i]*axis[j];
                if(entry!=0.)matrix[3*a+i][3*b+j]+=entry;
            }
    });
    std::vector<double> diagonal(rhs.size());
    for(const auto i:free)diagonal[i]=matrix[i][i];
    for(const auto i:free) {
        auto& row=matrix[i];
        const double pivot=row.at(i);
        if(!std::isfinite(pivot)||pivot<=diagonal[i]*1e-12)
            throw std::domain_error("Unstable truss or insufficient restraints");
        for(auto p=std::next(row.begin());p!=row.end();++p){
            const auto ratio=p->second/pivot;
            rhs[p->first]-=ratio*rhs[i];
            auto& target=matrix[p->first];
            for(auto q=p;q!=row.end();++q)target[q->first]-=ratio*q->second;
        }
    }
    const auto u=[&](std::size_t i)->double& {return result.displacement_mm[i/3][i%3];};
    for(auto it=free.rbegin();it!=free.rend();++it) {
        const auto i=*it;
        auto sum=rhs[i];
        for(auto [j,k]:matrix[i])if(j!=i)sum-=k*u(j);
        u(i)=sum/matrix[i].at(i);
        require(std::isfinite(u(i)));
    }
    elements([&](const Member& m,Vector axis,double k){
        double extension=0.;
        for(int i=0;i<3;++i)extension+=axis[i]*(u(m.b*3+i)-u(m.a*3+i));
        const auto force=k*extension;require(std::isfinite(force));
        result.axial_N.push_back(force);
        for(int i=0;i<3;++i){
            result.reaction_N[m.a][i]-=force*axis[i];
            result.reaction_N[m.b][i]+=force*axis[i];
        }
    });
    for(const auto i:free)
        require(std::abs(result.reaction_N[i/3][i%3])<=1e-8*std::max(1.,max_force));
    return result;
}

Definition bindings(std::span<const Line> lines,const Mesh& mesh,bool crossings,const Definition* previous) {
    using namespace document;
    Definition d;
    d.connect_crossings=crossings;
    if(previous){
        validate_truss(*previous,true);
        require(previous->connect_crossings==crossings);
        d.sketches=previous->sketches;
    }
    std::map<TrussSketch,unsigned> sources;
    for(unsigned i=0;i<d.sketches.size();++i)sources.emplace(d.sketches[i],i);
    std::map<Source,std::pair<unsigned,const Line*>> input;
    for(const auto& l:lines){
        const auto& s=l.source;
        TrussSketch sk{s.occurrence,s.occurrence.empty()?std::string{}:s.document,s.sketch};
        const auto [it,added]=sources.emplace(sk,unsigned(d.sketches.size()));
        if(added){require(!previous);d.sketches.push_back(sk);}
        require(input.emplace(s,std::pair{it->second,&l}).second);
    }
    d.joints.resize(mesh.nodes.size());
    for(const auto& m:mesh.members){
        const auto [source,l]=input.at(m.source);
        auto bind=[&](std::size_t node,double t){
            auto& anchors=d.joints.at(node).anchors;
            TrussAnchor key{source,m.source.segment,t==0.?l->first_point:t==1.?l->second_point:std::string{}};
            if(std::ranges::find(anchors,key)==anchors.end())anchors.push_back(std::move(key));
        };
        bind(m.a,m.begin);bind(m.b,m.end);
        d.sections.push_back({source,m.source.segment,unsigned(m.a),unsigned(m.b),210000.,100.});
    }
    for(auto& j:d.joints)std::ranges::sort(j.anchors);
    validate_truss(d,true);
    if(!previous)return d;

    // Anchor sets identify real endpoints, T-joints and intersections independently
    // of lengths or traversal order. Never guess when the connectivity changed.
    require(previous->joints.size()==d.joints.size() && previous->sections.size()==d.sections.size());
    std::map<std::vector<TrussAnchor>,unsigned> old;
    for(unsigned i=0;i<previous->joints.size();++i)old.emplace(previous->joints[i].anchors,i);
    std::vector<unsigned> indices;
    for(auto& joint:d.joints){
        const auto index=old.at(joint.anchors);
        indices.push_back(index);
        joint=previous->joints[index];
    }
    std::map<std::pair<unsigned,unsigned>,const TrussSection*> sections;
    for(const auto& m:previous->sections)sections.emplace(std::minmax(m.first,m.second),&m);
    for(auto& m:d.sections){
        const auto* original=sections.at(std::minmax(indices[m.first],indices[m.second]));
        require(m.sketch==original->sketch && m.segment==original->segment);
        m.young_MPa=original->young_MPa;m.area_mm2=original->area_mm2;
    }
    return d;
}
} // namespace zima::workspace::truss
