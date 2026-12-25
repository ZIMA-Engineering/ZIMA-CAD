#include <zima/workspace/truss_modes.hpp>
#include <optional>
#include <random>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <numbers>
#include <set>
#include <stdexcept>

namespace zima::workspace::truss {
namespace {
Point sub(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Point scale(Point a,double t){return {a.x*t,a.y*t,a.z*t};}
double dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Point cross(Point a,Point b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
double length(Point a){return std::hypot(a.x,a.y,a.z);}
void require(bool ok){if(!ok)throw std::invalid_argument("Invalid truss input");}
Point add(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Point unit(Point v){const auto l=length(v);require(l>0.&&std::isfinite(l));return scale(v,1./l);}
Point rotate(Point v,Point normal,double angle){
    const auto c=std::cos(angle),s=std::sin(angle);
    return add(add(scale(v,c),scale(cross(normal,v),s)),scale(normal,(1-c)*dot(normal,v)));
}
Point at(Point a,Point b,const CircularPath& arc,double t){
    if(t==0.)return a;
    if(t==1.)return b;
    if(arc.sweep==0.)return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t)};
    return add(arc.center,rotate(sub(a,arc.center),arc.normal,t*arc.sweep));
}
Point interpolate(const Line& line,double t){return at(line.a,line.b,line.arc,t);}
Point radial(const Line& l){return sub(l.a,l.arc.center);}
struct Cuts {
    const Line& line;
    Point direction;
    double size;
    std::vector<double> stops{0.,1.};
    explicit Cuts(const Line& l):line(l),direction(sub(l.b,l.a)),size(length(direction)) {
        require(std::isfinite(size)&&size>tolerance_mm);
        if(l.arc.sweep!=0.){
            const auto v=radial(l);
            const auto& c=l.arc;
            require(std::abs(c.sweep)<2*std::numbers::pi&&std::abs(length(c.normal)-1)<1e-10&&
                    std::abs(dot(v,c.normal))<=tolerance_mm&&length(v)>tolerance_mm&&
                    length(sub(add(c.center,rotate(v,c.normal,c.sweep)),l.b))<=tolerance_mm);
            size=length(v)*std::abs(c.sweep);
        }
    }
    double parameter(Point p)const{
        if(length(sub(p,line.a))<=tolerance_mm)return 0.;
        if(length(sub(p,line.b))<=tolerance_mm)return 1.;
        double t;
        if(line.arc.sweep){
            const auto v=radial(line),w=sub(p,line.arc.center);
            double a=std::atan2(dot(line.arc.normal,cross(v,w)),dot(v,w));
            if(a*line.arc.sweep<0)a+=std::copysign(2*std::numbers::pi,line.arc.sweep);
            t=a/line.arc.sweep;
        }else t=dot(sub(p,line.a),direction)/(size*size);
        return t>0.&&t<1.&&length(sub(p,interpolate(line,t)))<=tolerance_mm?t:-1.;
    }
    bool cut_at(Point p){
        const auto t=parameter(p);
        if(t>0.&&t<1.){stops.push_back(t);return true;}
        return false;
    }
};
// Exact supporting circles. Test both finite sweeps in 3D before inserting a joint.
void intersect_arc(Cuts& u,Cuts& v,bool join){
    const bool a=u.cut_at(v.line.a),b=u.cut_at(v.line.b);
    const bool c=v.cut_at(u.line.a),d=v.cut_at(u.line.b);
    const auto& p=u.line.arc;
    const auto& q=v.line.arc;
    const double r=length(radial(u.line));
    const auto candidate=[&](Point point){
        const double s=u.parameter(point),t=v.parameter(point);
        if(s>0.&&s<1.&&t>0.&&t<1.){u.stops.push_back(s);v.stops.push_back(t);}
    };
    const auto line_circle=[&](Point origin,Point along){
        const auto foot=add(origin,scale(along,dot(sub(p.center,origin),along)));
        const double dist=length(sub(foot,p.center));
        if(dist>r+tolerance_mm)return;
        const double span=std::sqrt(std::max(0.,(r-dist)*(r+dist)));
        candidate(add(foot,scale(along,span)));candidate(sub(foot,scale(along,span)));
    };
    if(!q.sweep){
        if(!join)return;
        const auto dir=unit(v.direction);
        const double cosine=dot(dir,p.normal),offset=dot(sub(p.center,v.line.a),p.normal);
        if(std::abs(cosine)*v.size<=tolerance_mm&&std::abs(offset)<=tolerance_mm)
            line_circle(v.line.a,dir);
        else if(cosine!=0.)candidate(add(v.line.a,scale(dir,offset/cosine)));
        return;
    }
    const auto n=cross(p.normal,q.normal),delta=sub(q.center,p.center);
    const double h=dot(delta,p.normal),s=length(radial(v.line));
    if(length(n)>1e-12){
        if(join){
            const auto axis=unit(n),towards=cross(axis,p.normal);
            line_circle(add(p.center,scale(towards,dot(delta,q.normal)/dot(towards,q.normal))),axis);
        }
        return;
    }
    if(std::abs(h)>tolerance_mm)return;
    const double dist=length(delta);
    if(dist<=tolerance_mm){
        if(std::abs(r-s)<=tolerance_mm)require(!a&&!b&&!c&&!d&&u.parameter(interpolate(v.line,.5))<0.);
        return;
    }
    if(!join||dist>r+s+tolerance_mm||dist<std::abs(r-s)-tolerance_mm)return;
    const auto dir=unit(delta);
    line_circle(add(p.center,scale(dir,.5*(dist+(r-s)*(r+s)/dist))),unit(cross(p.normal,dir)));
}
void intersect(Cuts& u,Cuts& v,bool join) {
    if(u.line.arc.sweep)return intersect_arc(u,v,join);
    if(v.line.arc.sweep)return intersect_arc(v,u,join);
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
Mesh split_paths(std::span<const Line> lines,bool join,bool frame) {
    require(!lines.empty());
    std::vector<Cuts> cuts;
    std::set<Source> ids;
    for(const auto& l:lines){
        require(!l.source.segment.empty() && ids.insert(l.source).second);
        cuts.emplace_back(l);
    }
    // Broad phase in X. Full 3D distance is mandatory even in a planar study.
    std::vector<std::size_t> order(lines.size());std::iota(order.begin(),order.end(),0);
    struct Box{Point low,high;};
    std::vector<Box> boxes;
    for(const auto& l:lines){
        auto a=l.a,b=l.b;
        if(l.arc.sweep){
            const auto r=length(radial(l));
            a=sub(l.arc.center,{r,r,r});b=add(l.arc.center,{r,r,r});
        }
        boxes.push_back({{std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)},
                         {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}});
    }
    const auto low=[&](auto i){return boxes[i].low.x;};
    std::ranges::stable_sort(order,{},low);
    for(std::size_t i=0;i<order.size();++i){
        const auto& a=boxes[order[i]];
        for(auto j=i+1;j<order.size()&&low(order[j])<=a.high.x+tolerance_mm;++j){
            const auto& b=boxes[order[j]];
            if(a.high.y+tolerance_mm<b.low.y||b.high.y+tolerance_mm<a.low.y||
               a.high.z+tolerance_mm<b.low.z||b.high.z+tolerance_mm<a.low.z)continue;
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
            // Circle overlap is rejected on the exact swept domains above.
            require(a!=b&&((frame&&c.line.arc.sweep)||edges.emplace(std::min(a,b),std::max(a,b)).second));
            auto arc=c.line.arc;arc.sweep*=t-start;
            mesh.members.push_back({c.line.source,a,b,start,t,arc});
            a=b;start=t;
        }
    }
    return mesh;
}

}
Mesh split(std::span<const Line> lines,bool join){return split_paths(lines,join,false);}
Mesh split_frame_paths(std::span<const Line> lines){return split_paths(lines,true,true);}

namespace {
using SymmetricRows=std::vector<std::map<std::size_t,double>>;
struct Stiffness {
    SymmetricRows matrix;
    std::vector<std::size_t> free;
};
template<class Displacement>
void solve_equations(std::vector<std::map<std::size_t,double>>& matrix,std::vector<double>& rhs,
                     const std::vector<std::size_t>& free,Displacement u) {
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
    for(auto it=free.rbegin();it!=free.rend();++it) {
        const auto i=*it;
        auto sum=rhs[i];
        for(auto [j,k]:matrix[i])if(j!=i)sum-=k*u(j);
        u(i)=sum/matrix[i].at(i);
        require(std::isfinite(u(i)));
    }
}
}

// Pin-jointed members in N and mm. Eliminate fixed DOFs exactly. Sparse
// symmetric elimination checks every pivot, including unloaded mechanisms.
static Result pin_truss(const Mesh& mesh,std::span<const Section> sections,std::span<const Condition> conditions,Stiffness* assembled) {
    const auto count=mesh.nodes.size();
    require(count>0 && !mesh.members.empty() && sections.size()==mesh.members.size() && conditions.size()==count);
    for(const auto& m:mesh.members)require(!m.arc.sweep);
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
            const auto& t=sections[i].temperature;
            const double free_extension=size*(t.expansion_per_K*t.delta_K);
            require(std::isfinite(k*free_extension));
            visit(m,Vector{unit.x,unit.y,unit.z},k,free_extension);
        }
    };
    elements([&](const Member& m,Vector axis,double k,double free_extension){
        // Equivalent nodal loads enter only the linear system. Reactions
        // are recovered from the mechanical elongation below.
        const double thermal=k*free_extension;
        max_force=std::max(max_force,std::abs(thermal));
        for(int i=0;i<3;++i){
            rhs[3*m.a+i]-=thermal*axis[i];
            rhs[3*m.b+i]+=thermal*axis[i];
        }
        for(auto a:{m.a,m.b})for(auto b:{m.a,m.b})
            for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
                if(conditions[a].fixed[i]||conditions[b].fixed[j]||3*a+i>3*b+j)continue;
                const auto entry=(a==b?k:-k)*axis[i]*axis[j];
                if(entry!=0.)matrix[3*a+i][3*b+j]+=entry;
            }
    });
    if(assembled){*assembled={std::move(matrix),std::move(free)};return {};}
    const auto u=[&](std::size_t i)->double& {return result.displacement_mm[i/3][i%3];};
    solve_equations(matrix,rhs,free,u);
    elements([&](const Member& m,Vector axis,double k,double free_extension){
        double extension=0.;
        for(int i=0;i<3;++i)extension+=axis[i]*(u(m.b*3+i)-u(m.a*3+i));
        const auto force=k*(extension-free_extension);require(std::isfinite(force));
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

Result solve(const Mesh& mesh,std::span<const Section> sections,std::span<const Condition> conditions) {
    return pin_truss(mesh,sections,conditions,nullptr);
}

namespace {
Point transverse_axis(Point x){
    const auto h=cross(Point{0,0,1},x);
    return unit(length(h)>1e-10?h:cross(x,Point{1,0,0}));
}
}

// Rigid joints, small deflections. Each Euler-Bernoulli member has six
// independent strain modes. Assemble the energy k*(B u)^2/2 of each mode
// in world coordinates, then reuse B to recover work-conjugate end actions.
Point gravity_direction(const document::MemberGravity& g){
    const auto trig=[](double degrees){
        const double a=std::remainder(degrees,360.);
        // Axis presets must have exactly zero off-axis components.
        if(a==0.)return std::pair{1.,0.};
        if(std::abs(a)==90.)return std::pair{0.,std::copysign(1.,a)};
        if(std::abs(a)==180.)return std::pair{-1.,0.};
        const double r=a*(std::numbers::pi/180.);
        return std::pair{std::cos(r),std::sin(r)};
    };
    const auto [ca,sa]=trig(g.azimuth_deg);
    const auto [ce,se]=trig(g.elevation_deg);
    return {ca*ce,sa*ce,se};
}

static double member_length(const Mesh& mesh,const Member& m){
    const auto a=mesh.nodes.at(m.a);
    return m.arc.sweep?std::abs(m.arc.sweep)*length(sub(a,m.arc.center)):length(sub(a,mesh.nodes.at(m.b)));
}

Point MassSummary::centroid_mm(double density)const{
    const double total=kg(density);
    require(total>0.&&std::isfinite(total));
    return scale(add(fixed_moment,scale(volume_moment,density)),1./total);
}
MassSummary mass_summary(const Mesh& mesh,const Definition& d){
    require(mesh.members.size()==d.sections.size()&&mesh.nodes.size()==d.joints.size());
    MassSummary out;
    for(std::size_t i=0;i<mesh.nodes.size();++i){
        const double mass=d.joints[i].mass_kg;
        out.points_kg+=mass;
        out.fixed_moment=add(out.fixed_moment,scale(mesh.nodes[i],mass));
    }
    out.fixed_kg=out.points_kg;
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto& m=mesh.members[i];
        const auto& s=d.sections[i];
        const auto a=mesh.nodes.at(m.a),b=mesh.nodes.at(m.b);
        const double volume=member_length(mesh,m)*s.area_mm2*1.e-9;
        auto center=scale(add(a,b),.5);
        if(m.arc.sweep){
            // Exact centroid of a circular line, at R sin(theta/2)/(theta/2).
            const double h=.5*m.arc.sweep;
            center=add(m.arc.center,scale(sub(on_path(a,b,m.arc,.5),m.arc.center),std::sin(h)/h));
        }
        if(s.material){
            const auto mass=volume*s.material->density_kg_m3;
            out.fixed_kg+=mass;
            out.fixed_moment=add(out.fixed_moment,scale(center,mass));
        }else{
            out.volume_m3+=volume;
            out.volume_moment=add(out.volume_moment,scale(center,volume));
        }
    }
    require(std::isfinite(out.kg(d.gravity.density_kg_m3))&&out.kg(d.gravity.density_kg_m3)>0.);
    return out;
}
double member_mass_kg(const Mesh& mesh,const Definition& d){
    return mass_summary(mesh,d).kg(d.gravity.density_kg_m3);
}

struct CableState { bool cable{},taut{}; double initial_N{}; };
static FrameResult straight_frame(const Mesh& mesh,const Definition& d,Stiffness* assembled=nullptr,
                                  std::span<const CableState> cables={},std::span<const Point> weights={}) {
    const auto n=mesh.nodes.size();
    require(d.frame&&n==d.joints.size()&&mesh.members.size()==d.sections.size());
    FrameResult out;
    if(!weights.empty())out.weight.resize(mesh.members.size());
    out.displacement_mm.resize(n);out.rotation_rad.resize(n);
    for(const auto& j:d.joints)out.hinged.push_back(j.rotation.hinged);
    out.reaction_N.resize(n);out.reaction_Nmm.resize(n);
    const auto count=6*n;
    std::vector<std::map<std::size_t,double>> matrix(count);
    std::vector<double> rhs(count),u(count),residual(count),magnitude(count);
    const auto acceleration=weights.empty()?Point{}:scale(gravity_direction(d.gravity),d.gravity.acceleration_m_s2);
    const Vector g{acceleration.x,acceleration.y,acceleration.z};
    std::vector<std::size_t> free;
    const auto fixed=[&](std::size_t i){
        const auto& j=d.joints[i/6];
        return i%6<3?j.fixed[i%6]:j.rotation.hinged||j.rotation.fixed_rotation[i%6-3];
    };
    for(std::size_t i=0;i<count;++i){
        const auto& j=d.joints[i/6];
        rhs[i]=i%6<3?j.force_N[i%6]+g[i%6]*j.mass_kg:j.rotation.moment_Nmm[i%6-3];
        require(std::isfinite(rhs[i]));
        residual[i]=-rhs[i];magnitude[i]=std::abs(rhs[i]);
        if(!fixed(i))free.push_back(i);
    }

    using Row=std::array<double,12>;
    // A long chain of short members can magnify roundoff in nearly zero
    // components. Refine against element equilibrium using the existing
    // triangular factors, without factoring a second global matrix.
    auto load=rhs;
    std::vector<double> roundoff(count);
    for(int pass=0;pass<=2;++pass){
        const bool recover=pass!=0;
        if(pass==2){
            for(auto i:free){
                const auto& row=matrix[i];
                const auto ratio=residual[i]/row.at(i);
                for(auto it=std::next(row.begin());it!=row.end();++it)residual[it->first]-=it->second*ratio;
            }
            for(auto it=free.rbegin();it!=free.rend();++it){
                const auto i=*it;
                for(auto [j,k]:matrix[i])if(j!=i)residual[i]-=k*residual[j];
                residual[i]/=matrix[i].at(i);
                u[i]-=residual[i];
                require(std::isfinite(u[i]));
            }
            out.axial_N.clear();out.end_moment_Nmm.clear();
            for(std::size_t i=0;i<count;++i){residual[i]=-rhs[i];magnitude[i]=std::abs(rhs[i]);}
        }
        for(std::size_t m=0;m<mesh.members.size();++m){
            const auto& edge=mesh.members[m];
            const auto& s=d.sections[m];
            require(edge.a==s.first&&edge.b==s.second);
            const auto& b=s.bending;
            const auto delta=sub(mesh.nodes[edge.b],mesh.nodes[edge.a]);
            const double L=length(delta);
            require(std::isfinite(L)&&L>tolerance_mm);
            const auto x=scale(delta,1./L);
            const auto y0=transverse_axis(x);
            const double angle=std::remainder(b.roll_deg,360.)*(std::numbers::pi/180.);
            const auto y=sub(scale(y0,std::cos(angle)),scale(cross(x,y0),-std::sin(angle)));
            const auto z=cross(x,y);
            const auto index=[&](int i){return 6*(i<6?edge.a:edge.b)+i%6;};
            Row action{};
            const auto mode=[&](double k,Point ua,Point ra,Point ub,Point rb,double free_extension=0.) {
                require(k>0.&&std::isfinite(k));
                const Row B{ua.x,ua.y,ua.z,ra.x,ra.y,ra.z,ub.x,ub.y,ub.z,rb.x,rb.y,rb.z};
                if(recover){
                    double strain=0.;
                    for(int i=0;i<12;++i)strain+=B[i]*u[index(i)];
                    if(pass==2){
                        // Bound cancellation in the local dot product. This
                        // term vanishes for an unloaded, stationary span.
                        double sum=std::abs(free_extension);
                        for(int i=0;i<12;++i)sum+=std::abs(B[i]*u[index(i)]);
                        for(int i=0;i<12;++i)
                            roundoff[index(i)]+=32*std::numeric_limits<double>::epsilon()*k*std::abs(B[i])*sum;
                    }
                    const auto f=k*(strain-free_extension);
                    require(std::isfinite(f));
                    for(int i=0;i<12;++i)action[i]+=B[i]*f;
                    return;
                }
                if(free_extension!=0.){
                    const double force=k*free_extension;
                    require(std::isfinite(force));
                    for(int i=0;i<12;++i)load[index(i)]+=B[i]*force;
                }
                for(int i=0;i<12;++i)if(B[i]!=0.&&!fixed(index(i)))
                    for(int j=0;j<12;++j)if(B[j]!=0.&&index(i)<=index(j)&&!fixed(index(j)))
                        matrix[index(i)][index(j)]+=k*B[i]*B[j];
            };
            // Uniform section temperature changes only the axial mode.
            const auto cable=cables.empty()?CableState{}:cables[m];
            const double axial=s.young_MPa*s.area_mm2/L;
            if(!cable.cable||cable.taut)
                mode(axial,scale(x,-1),{},x,{},
                     L*(s.temperature.expansion_per_K*s.temperature.delta_K)-cable.initial_N/axial);
            const bool pinA=cable.cable||out.hinged[edge.a],pinB=cable.cable||out.hinged[edge.b];
            if(!pinA&&!pinB)mode(b.shear_MPa*b.torsion_mm4/L,{},scale(x,-1),{},x);
            // Change in end slope and rotation relative to the chord.
            const auto bend=[&](Point transverse,Point axis,double inertia){
                const double k=s.young_MPa*inertia/L;
                // Condense free end rotations locally. One hinge leaves 3EI/L
                // acting on the opposite end relative to the chord. Two
                // hinges leave only axial stiffness under nodal loading.
                if(pinA&&pinB)return;
                if(pinA||pinB){
                    const auto arm=scale(axis,-L);
                    mode(3.*k/(L*L),scale(transverse,-1),pinA?Point{}:arm,transverse,pinB?Point{}:arm);
                    return;
                }
                mode(k,{},scale(axis,-1),{},axis);
                const auto arm=scale(axis,-L/2.);
                mode(12.*k/(L*L),scale(transverse,-1),arm,transverse,arm);
            };
            bend(y,z,b.iz_mm4);
            bend(z,scale(y,-1),b.iy_mm4);
            // Integrate the uniform load on this span. Condense a released
            // rotation in the load vector as well as in the stiffness.
            // Retain the centre-section resultant before subtracting weight.
            const double mid_axial=dot(x,{action[6],action[7],action[8]});
            if(!weights.empty()){
                const auto force=weights[m];
                const auto parallel=scale(x,dot(force,x));
                const auto normal=sub(force,parallel);
                const auto offset=scale(normal,cable.cable?0.:(int(pinB)-int(pinA))*.125);
                const auto fa=add(scale(force,.5),offset),fb=sub(scale(force,.5),offset);
                const auto couple=scale(cross(x,force),L/(pinA||pinB?8.:12.));
                const auto ma=pinA?Point{}:couple,mb=pinB?Point{}:scale(couple,-1.);
                const Row equivalent{fa.x,fa.y,fa.z,ma.x,ma.y,ma.z,fb.x,fb.y,fb.z,mb.x,mb.y,mb.z};
                for(int i=0;i<12;++i){
                    require(std::isfinite(equivalent[i]));
                    if(recover)action[i]-=equivalent[i];
                    else load[index(i)]+=equivalent[i];
                }
                if(!recover&&!cable.cable){
                    auto& field=out.weight[m].emplace_back();
                    field.axial=scale(parallel,.5/axial);
                    field.bending=scale(add(scale(y,dot(force,y)/b.iz_mm4),scale(z,dot(force,z)/b.iy_mm4)),
                                        L*L*L/(24.*s.young_MPa));
                    require(std::isfinite(length(field.axial))&&std::isfinite(length(field.bending)));
                }
            }
            if(!recover)continue;
            for(int i=0;i<12;++i){
                residual[index(i)]+=action[i];
                magnitude[index(i)]+=std::abs(action[i]);
            }
            out.axial_N.push_back(mid_axial);
            const auto moment=[&](int i){
                const Point v{action[i],action[i+1],action[i+2]};
                return Vector{dot(x,v),dot(y,v),dot(z,v)};
            };
            out.end_moment_Nmm.push_back({moment(3),moment(9)});
        }
        if(!recover){
            if(assembled){*assembled={std::move(matrix),std::move(free)};return {};}
            solve_equations(matrix,load,free,[&](std::size_t i)->double&{return u[i];});
        }else if(std::ranges::all_of(free,[&](auto i){return std::abs(residual[i])<=1.e-7*std::max(1.,magnitude[i]);}))break;
    }
    for(std::size_t i=0;i<count;++i){
        require(std::isfinite(residual[i]));
        if(!fixed(i))require(std::isfinite(roundoff[i])&&std::abs(residual[i])<=1.e-7*std::max(1.,magnitude[i])+roundoff[i]);
        auto& displacements=i%6<3?out.displacement_mm:out.rotation_rad;
        auto& reactions=i%6<3?out.reaction_N:out.reaction_Nmm;
        displacements[i/6][i%3]=u[i];
        reactions[i/6][i%3]=residual[i];
    }
    return out;
}

Point on_path(Point a,Point b,const CircularPath& arc,double t){
    return at(a,b,arc,t);
}

// Internal facets have rigid joints and no user-authored IDs. The midpoint
// defines zero roll. Parallel transport about the plane normal avoids a
// reference switch at vertical tangents.
static void refine_frame(const Mesh& mesh,const Definition& d,double max_angle,unsigned minimum,
                         Mesh& fine,Definition& input,std::vector<std::size_t>& first){
    fine.nodes=mesh.nodes;
    input.frame=true;input.joints=d.joints;input.gravity=d.gravity;
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto& m=mesh.members[i];
        const auto& section=d.sections[i];
        require(section.first==m.a&&section.second==m.b);
        first.push_back(fine.members.size());
        const auto& arc=m.arc;
        if(!arc.sweep&&minimum==1){
            fine.members.push_back(m);input.sections.push_back(section);continue;
        }
        const int half=std::max(1,int(std::ceil(std::abs(arc.sweep)*90/(max_angle*std::numbers::pi))));
        const int n=arc.sweep?std::max(int(minimum),2*half):int(minimum);
        const auto a=mesh.nodes.at(m.a),b=mesh.nodes.at(m.b);
        const auto y=transverse_axis(unit(sub(b,a)));
        auto left=m.a;
        for(int j=0;j<n;++j){
            auto right=m.b;
            if(j+1<n){
                right=fine.nodes.size();
                fine.nodes.push_back(at(a,b,arc,double(j+1)/n));
                input.joints.emplace_back();
            }
            const auto tangent=unit(sub(fine.nodes[right],fine.nodes[left]));
            const auto base=transverse_axis(tangent);
            const auto target=rotate(y,arc.normal,arc.sweep*((j+.5)/n-.5));
            auto seg=section;
            seg.first=unsigned(left);seg.second=unsigned(right);
            if(arc.sweep)seg.bending.roll_deg+=std::atan2(dot(target,cross(tangent,base)),dot(target,base))*180/std::numbers::pi;
            fine.members.push_back({m.source,left,right,0.,1.});
            input.sections.push_back(seg);
            left=right;
        }
    }
    first.push_back(fine.members.size());
}

// A taut cable contributes exactly one strain mode. At each equilibrium
// check both directions of the unilateral law, including slack members
// which may have stretched again as neighbouring loads were redistributed.
static FrameResult cable_equilibrium(const Mesh& mesh,const Definition& d,const CableForces& cables,
                                     std::span<const Point> weights) {
    if(cables.empty()&&d.frame)return straight_frame(mesh,d,nullptr,{},weights);
    auto input=d;
    input.frame=true;
    std::vector<bool> rotational(mesh.nodes.size());
    std::vector<CableState> state(mesh.members.size());
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto& m=mesh.members[i];
        require(m.a<mesh.nodes.size()&&m.b<mesh.nodes.size());
        const auto it=cables.find(i);
        if(it!=cables.end())state[i]={true,true,it->second};
        else if(d.frame)rotational[m.a]=rotational[m.b]=true;
        // A bilateral truss uses the same purely axial mode as a taut
        // tie, but is never in the unilateral pivot set. Its self-weight
        // stays split equally between the two nodes.
        else state[i]={true,true,0.};
    }
    // A joint incident only to cables has no rotational degrees of freedom.
    // Never release a beam end just because the same joint carries a cable.
    for(std::size_t i=0;i<rotational.size();++i)if(!rotational[i]){
        auto& rotation=input.joints[i].rotation;
        for(int k=0;k<3;++k)require(rotation.fixed_rotation[k]||rotation.moment_Nmm[k]==0.);
        rotation.hinged=true;
    }
    // Start taut. Pivot the most violated member, refactor and check every
    // cable again. A mechanism or cycling set must never yield a partial result.
    std::set<std::vector<bool>> visited;
    for(std::size_t step=0;step<4*cables.size()+16;++step){
        std::vector<bool> active;
        for(const auto& [i,force]:cables)active.push_back(state[i].taut);
        if(!visited.insert(std::move(active)).second)break;
        auto out=straight_frame(mesh,input,nullptr,state,weights);
        std::size_t pivot=state.size();
        double worst=-1.;
        for(const auto& [i,initial]:cables){
            const auto& m=mesh.members[i];
            const auto& s=d.sections[i];
            const auto delta=sub(mesh.nodes[m.b],mesh.nodes[m.a]);
            const auto L=length(delta);
            const auto x=scale(delta,1./L);
            const auto& a=out.displacement_mm[m.a];
            const auto& b=out.displacement_mm[m.b];
            const auto extension=dot(x,{b[0]-a[0],b[1]-a[1],b[2]-a[2]});
            const double k=s.young_MPa*s.area_mm2/L;
            const double trial=k*(extension-(L*(s.temperature.expansion_per_K*s.temperature.delta_K)-initial/k));
            require(std::isfinite(trial));
            const bool taut=state[i].taut;
            const double force=taut?out.axial_N[i]:trial;
            if((taut?force<=0.:force>0.)&&std::abs(force)>worst){
                pivot=i;
                worst=std::abs(force);
            }
        }
        if(pivot==state.size())return out;
        state[pivot].taut=!state[pivot].taut;
    }
    throw std::domain_error("Cable equilibrium did not converge");
}

static FrameResult frame_analysis(const Mesh& mesh,const Definition& d,double max_angle,const CableForces& cables){
    const auto weights=[&](const std::vector<std::size_t>& first){
        std::vector<Point> forces;
        if(!d.gravity.enabled)return forces;
        const auto g=scale(gravity_direction(d.gravity),1.e-9*d.gravity.acceleration_m_s2);
        forces.reserve(first.empty()?mesh.members.size():first.back());
        for(std::size_t i=0;i<mesh.members.size();++i){
            const auto count=first.empty()?1:first[i+1]-first[i];
            const auto volume=d.sections[i].area_mm2*member_length(mesh,mesh.members[i]);
            const auto& mat=d.sections[i].material;
            const double rho=mat?mat->density_kg_m3:d.gravity.density_kg_m3;
            forces.insert(forces.end(),count,scale(g,volume*rho/count));
        }
        return forces;
    };
    if(std::ranges::none_of(mesh.members,[](const auto& m){return m.arc.sweep!=0.;}))
        return cable_equilibrium(mesh,d,cables,weights({}));
    require(d.frame&&std::isfinite(max_angle)&&max_angle>=.1&&max_angle<=30.);
    Mesh fine;
    Definition input;
    std::vector<std::size_t> first;
    refine_frame(mesh,d,max_angle,1,fine,input,first);
    CableForces refined;
    for(const auto& [i,force]:cables)refined.emplace(first[i],force);
    const auto forces=weights(first);
    auto r=cable_equilibrium(fine,input,refined,forces);
    FrameResult out;
    if(!forces.empty())out.weight.resize(mesh.members.size());
    out.hinged.assign(r.hinged.begin(),r.hinged.begin()+mesh.nodes.size());
    out.arc_displacements.resize(mesh.members.size());
    out.arc_rotations.resize(mesh.members.size());
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto a=first[i],b=first[i+1]-1;
        const auto mid=(a+b)/2;
        // Transport both adjacent axial resultants to the midpoint station
        // before projecting onto its tangent. Each chord carries half its
        // weight between its middle section and that station.
        const auto half_step=mesh.members[i].arc.sweep/(2.*double(b-a+1));
        const auto axial=[&](std::size_t k,double sign){
            const auto& span=fine.members[k];
            const auto axis=unit(sub(fine.nodes[span.b],fine.nodes[span.a]));
            return r.axial_N[k]+(forces.empty()?0.:sign*.5*dot(axis,forces[k]));
        };
        out.axial_N.push_back(a==b?r.axial_N[a]:
            .5*(axial(mid,-1.)+axial(mid+1,1.))/std::cos(half_step));
        if(!forces.empty()){
            auto& field=out.weight[i];
            for(auto j=a;j<=b;++j)if(!r.weight[j].empty())field.push_back(r.weight[j].front());
        }
        out.end_moment_Nmm.push_back({r.end_moment_Nmm[a][0],r.end_moment_Nmm[b][1]});
        if(a==b)continue;
        // Resolve end couples in the transported axes at the actual ends.
        const auto& m=mesh.members[i];
        const auto x=unit(sub(mesh.nodes[m.b],mesh.nodes[m.a]));
        const auto y=rotate(transverse_axis(x),x,
            std::remainder(d.sections[i].bending.roll_deg,360.)*std::numbers::pi/180.);
        const auto normal=m.arc.normal;
        const Point local{dot(normal,x),dot(normal,y),dot(normal,cross(x,y))};
        for(int k=0;k<2;++k){
            auto& v=out.end_moment_Nmm.back()[k];
            const auto t=rotate({v[0],v[1],v[2]},local,k?-half_step:half_step);
            v={t.x,t.y,t.z};
        }
        auto& curve=out.arc_displacements[i];
        auto& rotation=out.arc_rotations[i];
        const auto append=[&](auto node){
            curve.push_back(r.displacement_mm[node]);rotation.push_back(r.rotation_rad[node]);
        };
        append(fine.members[a].a);
        for(auto j=a;j<=b;++j)append(fine.members[j].b);
    }
    const auto n=mesh.nodes.size();
    const auto take=[&](auto& from){from.resize(n);return std::move(from);};
    out.displacement_mm=take(r.displacement_mm);out.rotation_rad=take(r.rotation_rad);
    out.reaction_N=take(r.reaction_N);out.reaction_Nmm=take(r.reaction_Nmm);
    return out;
}

bool has_cables(const Definition& d){
    return std::ranges::any_of(d.sections,[](const auto& m){return m.cable_initial_N.has_value();});
}

FrameResult solve_frame(const Mesh& mesh,const Definition& d,double max_angle){
    document::validate_truss(d,true);
    require(mesh.nodes.size()==d.joints.size()&&mesh.members.size()==d.sections.size());
    CableForces cables;
    for(std::size_t i=0;i<d.sections.size();++i)if(const auto tension=d.sections[i].cable_initial_N){
        require(!mesh.members[i].arc.sweep);
        cables.emplace(i,*tension);
    }
    require(d.frame||!cables.empty()||d.gravity.enabled);
    auto out=frame_analysis(mesh,d,max_angle,cables);
    out.cables=std::move(cables);
    if(!d.frame){
        out.rotation_rad.clear();
        out.reaction_Nmm.clear();
        out.end_moment_Nmm.clear();
    }
    return out;
}

#include "truss_modes.inc"
#include "truss_harmonics.inc"

Definition bindings(std::span<const Line> lines,const Mesh& mesh,bool crossings,const Definition* previous) {
    using namespace document;
    Definition d;
    d.connect_crossings=crossings;
    if(previous){
        validate_truss(*previous,true);
        require(previous->connect_crossings==crossings);
        d.sketches=previous->sketches;
        d.profiles=previous->profiles;
        d.gravity=previous->gravity;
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
    d.frame=previous->frame;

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
    std::vector<unsigned> member_map(previous->sections.size()),node_map(indices.size());
    for(unsigned i=0;i<indices.size();++i)node_map.at(indices[i])=i;
    for(auto& m:d.sections){
        const auto* original=sections.at(std::minmax(indices[m.first],indices[m.second]));
        require(m.sketch==original->sketch && m.segment==original->segment);
        m.young_MPa=original->young_MPa;m.area_mm2=original->area_mm2;m.bending=original->bending;
        m.profile=original->profile;m.profile_deg=original->profile_deg;
        m.temperature=original->temperature;
        m.cable_initial_N=original->cable_initial_N;
        m.material=original->material;
        require(!m.cable_initial_N||!mesh.members[&m-d.sections.data()].arc.sweep);
        member_map.at(original-previous->sections.data())=unsigned(&m-d.sections.data());
    }
    for(auto p:previous->measurements){
        if(p.member){
            const auto& old=previous->sections.at(p.index);
            p.index=member_map.at(p.index);
            if(indices.at(d.sections.at(p.index).first)!=old.first)p.fraction=1.-p.fraction;
        }else p.index=node_map.at(p.index);
        d.measurements.push_back(p);
    }
    return d;
}
} // namespace zima::workspace::truss
