#include <zima/workspace/frame_layout.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace zima::workspace::frame {
namespace {
using kernel::dimension_add;
using kernel::dimension_sub;
using kernel::dimension_scale;
using kernel::dimension_dot;
using kernel::dimension_cross;
using kernel::dimension_unit;
using truss::tolerance_mm;
constexpr double angular=1.e-10;
double norm(Point p){return std::hypot(p.x,p.y,p.z);}
Point shift(Point p,Point direction,double amount){return dimension_add(p,dimension_scale(direction,amount));}
Point direction(const Line& line){return dimension_unit(dimension_sub(line.b,line.a));}
void require(bool ok){if(!ok)throw std::invalid_argument("Invalid planar frame layout");}
double width(const Settings& s){return s.quarter_turn?s.section.height_mm:s.section.width_mm;}
void validate(const Settings& s){
    require(!s.section.stock.empty());
    for(double d:{s.section.width_mm,s.section.height_mm})require(std::isfinite(d)&&d>tolerance_mm);
    for(double d:s.correction_mm)require(std::isfinite(d));
}
}
double Member::blank_mm() const {
    if(outline.empty())return 0.;
    double lo=dimension_dot(dimension_sub(outline.front(),midpoint),tangent),hi=lo;
    for(Point p:outline){
        const auto x=dimension_dot(dimension_sub(p,midpoint),tangent);
        lo=std::min(lo,x);hi=std::max(hi,x);
    }
    return hi-lo;
}

Layout prepare(std::span<const Line> lines){
    require(!lines.empty());
    for(const auto& l:lines)require(l.arc.sweep==0.);
    const auto mesh=truss::split(lines,true);
    Layout g;
    g.lines.assign(lines.begin(),lines.end());
    g.stations.resize(lines.size());
    const auto origin=lines.front().a,axis=direction(lines.front());
    Point best{};
    std::map<truss::Source,std::size_t> ids;
    for(std::size_t i=0;i<lines.size();++i){
        ids.emplace(lines[i].source,i);
        for(Point p:{lines[i].a,lines[i].b}){
            const auto v=dimension_cross(axis,dimension_sub(p,origin));
            if(norm(v)>norm(best))best=v;
        }
    }
    // Prefer +Z for XY, then +Y for a vertical plane. Collinear inputs
    // have no unique working plane, so project the default up direction.
    if(norm(best)<=tolerance_mm){
        const Point up=std::abs(axis.z)<1.-angular?Point{0,0,1}:Point{0,1,0};
        best=shift(up,axis,-dimension_dot(up,axis));
    }
    g.normal=dimension_unit(best);
    if((std::abs(g.normal.z)>angular?g.normal.z:std::abs(g.normal.y)>angular?g.normal.y:g.normal.x)<0.)
        g.normal=dimension_scale(g.normal,-1.);
    for(const auto& l:lines)for(Point p:{l.a,l.b})
        if(std::abs(dimension_dot(dimension_sub(p,origin),g.normal))>tolerance_mm)g.spatial=true;
    for(Point p:mesh.nodes)g.nodes.push_back(Node{p});
    for(const auto& edge:mesh.members){
        auto& stops=g.stations[ids.at(edge.source)];
        if(stops.empty())stops.push_back(edge.a);
        require(stops.back()==edge.a);
        stops.push_back(edge.b);
    }
    std::vector<int> continuous(g.nodes.size());
    for(std::size_t i=0;i<lines.size();++i){
        const auto& stops=g.stations[i];
        require(stops.size()>=2);
        for(auto n:stops){
            g.nodes[n].sources.push_back(i);
            if(n!=stops.front()&&n!=stops.back()){
                ++continuous[n];
                g.nodes[n].through=i;
            }
        }
    }
    g.independent=std::ranges::all_of(g.nodes,[](const auto& n){return n.sources.size()==1;});
    require(!g.spatial||g.independent);
    for(std::size_t i=0;i<g.nodes.size();++i){
        auto& n=g.nodes[i];
        if(n.sources.size()==1)continue;
        if(continuous[i]==1&&n.sources.size()==2)n.kind=Joint::Tee;
        else if(continuous[i]==1&&n.sources.size()==3){
            // The through member is one authored segment. Only the two
            // separately drawn branches end here. Never split the source.
            const auto across=dimension_cross(g.normal,direction(lines[*n.through]));
            double product=1.;
            for(auto j:n.sources)if(j!=*n.through)
                product*=dimension_dot(across,direction(lines[j]))*(g.stations[j].front()==i?1.:-1.);
            n.kind=product<0.?Joint::Cross:Joint::Manual;
        }else if(!continuous[i]&&n.sources.size()==2)n.kind=Joint::Mitre;
        else if(!continuous[i]){
            // A ray in the open cone of the other two is an inside brace.
            // Otherwise use adjacent angular sectors at the interior joint.
            n.kind=Joint::Radial;
            const auto ray=[&](std::size_t j){
                return dimension_scale(direction(lines[j]),g.stations[j].front()==i?1.:-1.);
            };
            auto cross=[&](Point a,Point b){return dimension_dot(g.normal,dimension_cross(a,b));};
            if(n.sources.size()==3)for(int j=0;j<3;++j){
                const auto a=ray(n.sources[(j+1)%3]),b=ray(n.sources[(j+2)%3]),v=ray(n.sources[j]);
                const double orientation=cross(a,b)>0?1.:-1.;
                if(std::abs(cross(a,b))<=angular||orientation*cross(a,v)<=angular||orientation*cross(v,b)<=angular)continue;
                n.kind=Joint::Mitre;
                n.brace=n.sources[j];
                std::rotate(n.sources.begin()+j,n.sources.begin()+j+1,n.sources.end());
                break;
            }
            if(!n.brace)std::ranges::sort(n.sources,{},[&](auto j){
                const auto v=ray(j);
                return std::atan2(cross(axis,v),dimension_dot(axis,v));
            });
        }
        else if(continuous[i]==int(n.sources.size()))n.kind=Joint::Free; // Independent crossing.
        else n.kind=Joint::Manual;
        if(n.kind!=Joint::Tee&&n.kind!=Joint::Cross)n.through.reset();
    }
    return g;
}

bool can_extend(const Layout& g,const Node& n){
    if(n.kind!=Joint::Mitre||n.sources.size()!=(n.brace?3u:2u))return false;
    return norm(dimension_cross(direction(g.lines.at(n.sources[0])),direction(g.lines.at(n.sources[1]))))>angular;
}

std::vector<Member> solve(const Layout& g,const Settings& defaults,const std::map<Position,Settings>& overrides){
    validate(defaults);
    std::vector<Member> members;
    members.reserve(g.lines.size());
    for(std::size_t i=0;i<g.lines.size();++i){
        const auto& stops=g.stations.at(i);
        Position key{i,stops.front(),stops.back()};
        const auto it=overrides.find(key);
        const auto& s=it==overrides.end()?defaults:it->second;
        validate(s);
        const auto a=g.nodes[key.first].location,b=g.nodes[key.last].location;
        const auto t=direction(g.lines[i]);
        const auto h=dimension_dot(dimension_sub(b,a),t)*.5;
        require(h>tolerance_mm*.5);
        // For independent spatial members a section needs a stable roll
        // direction independent of all other lines and the order of selection.
        const auto up=!g.spatial?g.normal:std::abs(t.z)<1.-angular?Point{0,0,1}:Point{0,1,0};
        members.push_back({key,s,shift(a,t,h),t,dimension_unit(dimension_cross(up,t)),{},{h,h},{0.,0.}});
    }
    // Resolve the frame before any inside ends. Neither Sketch selection
    // order nor reversal of a segment changes which faces support a brace.
    for(bool secondary:{false,true})for(auto& m:members){
        const auto key=m.position;
        const double half=.5*width(m.settings);
        for(int end=0;end<2;++end){
            const auto id=end?key.last:key.first;
            const auto& node=g.nodes[id];
            if(secondary!=(node.brace==key.source))continue;
            const auto inward=dimension_scale(m.tangent,end?-1.:1.);
            require(std::isfinite(node.gap_mm)&&node.gap_mm>=0.);
            m.reach_mm[end]+=m.settings.correction_mm[end];
            if(node.kind==Joint::Free)continue;
            if(node.kind==Joint::Manual){m.manual=true;continue;}
            const auto clip_end=[&](Member::EndPlane a,Member::EndPlane b){
                if(a.reach>b.reach)std::swap(a,b);
                m.reach_mm[end]=a.reach;m.slope[end]=a.slope;
                if(b.reach-a.reach<half*std::abs(b.slope-a.slope)-tolerance_mm)m.second_cut[end]=b;
            };
            if(node.kind==Joint::Radial){
                const auto count=node.sources.size();
                const auto j=std::size_t(std::ranges::find(node.sources,key.source)-node.sources.begin());
                auto bisector=[&](std::size_t neighbor){
                    const auto& peer=members.at(node.sources[neighbor]);
                    const auto ray=dimension_scale(peer.tangent,peer.position.first==id?1.:-1.);
                    // (u-v)·p = 0 bisects the actual angle between unit rays.
                    const auto plane=dimension_unit(dimension_sub(inward,ray));
                    const double c=dimension_dot(inward,plane);
                    require(c>angular);
                    return Member::EndPlane{m.reach_mm[end]-.5*node.gap_mm/c,dimension_dot(m.transverse,plane)/c};
                };
                clip_end(bisector((j+count-1)%count),bisector((j+1)%count));
                continue;
            }
            if(node.brace==key.source){
                require(std::isfinite(node.brace_gap_mm)&&node.brace_gap_mm>=0.);
                // The brace is the intersection of two half-spaces. Both
                // clearances are measured normally to the stock envelopes.
                auto limit=[&](std::size_t source){
                    const auto& rail=members.at(source);
                    const auto c=dimension_dot(inward,rail.transverse);
                    require(std::abs(c)>angular);
                    return Member::EndPlane{m.reach_mm[end]-(width(rail.settings)*.5+node.brace_gap_mm)/std::abs(c),
                        dimension_dot(m.transverse,rail.transverse)/c};
                };
                clip_end(limit(node.sources[0]),limit(node.sources[1]));
                continue;
            }
            const auto other=node.through.value_or(node.sources[node.sources[0]==key.source?1:0]);
            const auto& peer=members.at(other);
            Point plane{};
            double clearance{};
            if(node.extended){
                // The long end follows the far face of the other envelope.
                // Its mate stops on the near face, with normal clearance.
                require(can_extend(g,node)&&(*node.extended==key.source||*node.extended==other));
                plane=peer.transverse;
                const double offset=.5*width(peer.settings);
                clearance=*node.extended==key.source?-offset:offset+node.gap_mm;
            }else if(node.kind==Joint::Mitre){
                // Opposite signed distances to the two axes, divided by
                // their respective half-widths, coincide on the joint.
                const auto ray=dimension_scale(peer.tangent,peer.position.first==id?1.:-1.);
                const auto weighted=dimension_add(dimension_scale(inward,width(peer.settings)),
                                                  dimension_scale(ray,2.*half));
                plane=norm(weighted)<=angular*half?inward:dimension_unit(dimension_cross(g.normal,weighted));
                clearance=node.gap_mm*.5;
            }else{
                require(node.through==other);
                plane=peer.transverse;
                clearance=.5*width(peer.settings)+node.gap_mm;
            }
            double cosine=dimension_dot(inward,plane);
            if(std::abs(cosine)<=angular){m.manual=true;continue;}
            if(cosine<0.){plane=dimension_scale(plane,-1.);cosine=-cosine;}
            m.reach_mm[end]-=clearance/cosine;
            m.slope[end]=dimension_dot(plane,m.transverse)/cosine;
        }
    }
    for(auto& m:members){
        const double half=.5*width(m.settings);
        // The valid lateral interval is where the two bounds are ordered.
        // Both planes may pass the source Sketch, even on the same side.
        const double slope=m.slope[0]+m.slope[1];
        const double left=m.span_mm()-half*slope,right=m.span_mm()+half*slope;
        require(std::isfinite(left)&&std::isfinite(right));
        // A straight, square-ended blank is made by two positive, independent
        // extrusions. Never silently lengthen it if a correction passed zero.
        const bool square=m.slope[0]==0.&&m.slope[1]==0.;
        if(std::max(left,right)<=tolerance_mm||
           (square&&std::min(m.reach_mm[0],m.reach_mm[1])<=tolerance_mm)){
            m.manual=true;continue;
        }
        auto corner=[&](int side,double y){
            const double x=m.reach_mm[side]+y*m.slope[side];
            m.outline.push_back(shift(shift(m.midpoint,m.transverse,y),m.tangent,side?x:-x));
        };
        if(left>0.){corner(0,-half);corner(1,-half);}
        else corner(0,-m.span_mm()/slope);
        if(right>0.){corner(1,half);corner(0,half);}
        else corner(0,-m.span_mm()/slope);
        for(int end:{0,1})if(m.second_cut[end]){
            const auto plane=*m.second_cut[end];
            const auto inside=[&](Point p){
                const auto d=dimension_sub(p,m.midpoint);
                return plane.reach+plane.slope*dimension_dot(d,m.transverse)-(end?1.:-1.)*dimension_dot(d,m.tangent);
            };
            std::vector<Point> clipped;
            Point prev=m.outline.back();
            for(auto p:m.outline){
                const auto a=inside(prev),b=inside(p);
                if((a<0.)!=(b<0.))clipped.push_back(shift(prev,dimension_sub(p,prev),a/(a-b)));
                if(b>=0.)clipped.push_back(p);
                prev=p;
            }
            m.outline=std::move(clipped);
            if(m.outline.size()<3){m.manual=true;break;}
        }
    }
    return members;
}

namespace {
// The persisted gap moves both cut planes equally. Axial end corrections
// provide the remaining offset, including for different section widths.
struct MitreEnd {
    const Member& member;
    int end;
    double axial_scale;
};
MitreEnd mitre_end(const Node& n,std::span<const Member> members,int i){
    require(n.kind==Joint::Mitre&&!n.extended&&n.sources.size()==(n.brace?3u:2u)&&n.sources[0]<members.size()&&n.sources[1]<members.size());
    const auto& m=members[n.sources[i]];
    const auto& peer=members[n.sources[1-i]];
    const int end=m.position.first==peer.position.first||m.position.first==peer.position.last?0:1;
    require(!end||m.position.last==peer.position.first||m.position.last==peer.position.last);
    return {m,end,std::hypot(1.,m.slope[end])};
}
}
std::array<double,2> mitre_gaps(const Node& n,std::span<const Member> members){
    std::array<double,2> out;
    for(int i:{0,1}){
        const auto [m,end,scale]=mitre_end(n,members,i);
        out[i]=n.gap_mm*.5-m.settings.correction_mm[end]/scale;
    }
    return out;
}
void set_mitre_gaps(Node& n,std::span<const Member> members,std::map<Position,Settings>& edits,
                    std::array<double,2> distances){
    const auto sum=distances[0]+distances[1];
    require(std::isfinite(sum));
    const auto total=std::max(0.,sum);
    for(int i:{0,1}){
        const auto [m,end,scale]=mitre_end(n,members,i);
        auto settings=m.settings;
        settings.correction_mm[end]=(total*.5-distances[i])*scale;
        edits[m.position]=std::move(settings);
    }
    n.gap_mm=total;
}

std::optional<Match> match(const Member& a,const Member& b){
    if(a.manual||b.manual||a.settings.section.stock!=b.settings.section.stock||
       a.settings.section.width_mm!=b.settings.section.width_mm||
       a.settings.section.height_mm!=b.settings.section.height_mm||
       std::abs(a.span_mm()-b.span_mm())>tolerance_mm)return {};
    // All transforms are proper rotations in 3D. A width flip also flips
    // the height direction. Different roll is harmless for square cuts.
    const bool turn=a.settings.quarter_turn!=b.settings.quarter_turn &&
        a.settings.section.width_mm!=a.settings.section.height_mm;
    for(bool reverse:{false,true})for(bool flip:{false,true}){
        bool fits=true;
        for(int e=0;e<2;++e){
            const int j=reverse?1-e:e;
            const auto& a2=a.second_cut[e];const auto& b2=b.second_cut[j];
            if(bool(a2)!=bool(b2))fits=false;
            if(a2&&b2&&(turn||std::abs((a2->reach-a.reach_mm[e])-(b2->reach-b.reach_mm[j]))>tolerance_mm||
                std::abs(a2->slope-(flip?-b2->slope:b2->slope))*width(a.settings)*.5>tolerance_mm))fits=false;
            const double x=a.slope[e]*width(a.settings)*.5;
            const double y=b.slope[reverse?1-e:e]*width(b.settings)*.5;
            if((turn?std::abs(x)+std::abs(y):std::abs(x-(flip?-y:y)))>tolerance_mm)fits=false;
        }
        if(fits)return Match{reverse,flip};
    }
    return {};
}

std::vector<std::size_t> find_matches(std::span<const Member> members){
    std::vector<std::size_t> result;
    std::map<std::string,std::multimap<double,std::size_t>> masters;
    for(std::size_t i=0;i<members.size();++i){
        const auto& m=members[i];
        auto& group=masters[m.settings.section.stock];
        auto master=i;
        for(auto it=group.lower_bound(m.span_mm()-tolerance_mm);
            it!=group.end()&&it->first<=m.span_mm()+tolerance_mm;++it)
            if(match(members[it->second],m))master=std::min(master,it->second);
        if(master==i&&!m.manual)group.emplace(m.span_mm(),i);
        result.push_back(master);
    }
    return result;
}
} // namespace zima::workspace::frame
