#include <zima/workspace/frame_layout.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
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
double width(const Settings& s){return s.width();}
void validate(const Settings& s){
    require(!s.section.stock.empty());
    for(double d:{s.section.width_mm,s.section.height_mm})require(std::isfinite(d)&&d>tolerance_mm);
    require(std::isfinite(s.height_offset_mm)&&std::isfinite(s.angle())&&std::abs(s.angle())<=360.);
    for(auto gap:s.profile_gap_mm)if(gap)require(std::isfinite(*gap)&&*gap>=0.);
    for(double d:s.correction_mm)require(std::isfinite(d));
}
}
double Settings::sine() const {
    if(quarter_turn)return 1.;
    return std::fmod(roll_degrees,180.)==0.?0.:std::sin(roll_degrees*std::numbers::pi/180.);
}
double Settings::cosine() const {
    if(quarter_turn)return 0.;
    return std::fmod(std::abs(roll_degrees),180.)==90.?0.:std::cos(roll_degrees*std::numbers::pi/180.);
}
double Settings::width() const {
    return section.tube()?section.width_mm:std::abs(cosine())*section.width_mm+std::abs(sine())*section.height_mm;
}
double Settings::depth() const {
    return section.tube()?section.height_mm:std::abs(sine())*section.width_mm+std::abs(cosine())*section.height_mm;
}
double path_length(const Line& line){
    if(line.spline)return line.spline->length;
    return line.arc.sweep?norm(dimension_sub(line.a,line.arc.center))*std::abs(line.arc.sweep):
        norm(dimension_sub(line.b,line.a));
}
Point path_tangent(const Line& line,double fraction){
    if(!line.arc.sweep)return direction(line);
    const auto radial=dimension_sub(truss::on_path(line.a,line.b,line.arc,fraction),line.arc.center);
    return dimension_scale(dimension_unit(dimension_cross(line.arc.normal,radial)),std::copysign(1.,line.arc.sweep));
}
double Member::EndCircle::reach(double y) const {
    const double d=std::abs(y-across);
    return axial+branch*std::sqrt((radius-d)*(radius+d));
}
double Member::arc_reach(int end,double across) const {
    if(!arc_mitre[end])return reach_mm[end];
    // In the terminal tangent frame the plane is x = offset + slope*y.
    // Intersect it with the circle (x, y-R) of radius R-across, choosing
    // the root reached from the inside of this member.
    const auto r=bend_radius_mm,s=slope[end],h=*arc_mitre[end]+s*r;
    const auto ratio=h/((r-across)*std::hypot(1.,s));
    if(std::abs(ratio)>=1.)return std::numeric_limits<double>::quiet_NaN();
    return endpoint_reach_mm+r*(std::asin(ratio)-std::atan(s));
}
double Member::arc_blank_reach(int end) const {
    const auto half=.5*settings.width();
    return std::max(arc_reach(end,-half),arc_reach(end,half));
}
double Member::arc_cut_margin(int end) const {
    // Limit padding by both the inner tangency and the unoccupied arc.
    const auto distance=std::abs(*arc_mitre[end]+slope[end]*bend_radius_mm)/std::hypot(1.,slope[end]);
    const auto inner=bend_radius_mm-.5*settings.width();
    return std::min({1.,.25*(inner-distance),.125*(2.*std::numbers::pi*bend_radius_mm-blank_mm())});
}
double Member::rim_reach(int end,double across,double depth) const {
    if(bend_radius_mm)return arc_reach(end,across);
    const auto angle=cut_azimuth[end];
    const auto radial=angle==0.?across:across*std::cos(angle)+depth*std::sin(angle);
    double reach=reach_mm[end]+slope[end]*radial;
    if(const auto& plane=second_cut[end])reach=std::min(reach,plane->reach+plane->slope*across);
    if(const auto& arc=circular_cut[end]){
        const double limit=arc->reach(across);
        if(const auto& plane=second_cut[end])return std::min(limit,plane->reach+plane->slope*across);
        return limit;
    }
    for(const auto& cope:copes[end]){
        const auto d=cope.depth_sign*(depth-cope.depth_shift);
        double near=0.;
        if(cope.section.tube()){
            const auto r=.5*cope.section.width_mm+cope.gap;
            near=std::sqrt(std::max(0.,r*r-d*d));
        }else{
            // Intersect the two local stock bands with this depth plane.
            Settings rail{cope.section};rail.set_angle(cope.angle);
            near=std::numeric_limits<double>::infinity();
            double far=0.;
            auto bound=[&](double slope,double offset,double half){
                if(std::abs(slope)<angular){
                    if(std::abs(offset)>half+tolerance_mm)near=0.;
                    return;
                }
                double a=(-half-offset)/slope,b=(half-offset)/slope;
                if(a>b)std::swap(a,b);
                near=std::min(near,b);far=std::max(far,a);
            };
            bound(cope.across_sign*rail.sine(),-d*rail.cosine(),.5*rail.section.height_mm+cope.gap);
            bound(cope.across_sign*rail.cosine(),d*rail.sine(),.5*rail.section.width_mm+cope.gap);
            if(near<far)near=0.;
        }
        const double axis=reach_mm[end]+cope.axial_offset;
        const auto length=std::hypot(1.,cope.slope);
        if(cope.radius){
            const auto c=cope.across_sign*cope.radius/length;
            const auto r=cope.radius-cope.across_sign*near;
            const auto delta=across-c*cope.slope;
            if(r>std::abs(delta))return std::min(reach,axis-c+cope.across_sign*std::sqrt(r*r-delta*delta));
        }
        reach=std::min(reach,axis+cope.slope*across-near*length);
    }
    for(const auto& cut:saddles[end]){
        const double square=(cut.radius-depth)*(cut.radius+depth);
        if(square>=0.)reach=std::min(reach,reach_mm[end]+cut.slope*across-
            std::sqrt(square*(1.+cut.slope*cut.slope)));
    }
    return reach;
}
double Member::blank_mm() const {
    if(spline)return spline->length;
    if(bend_radius_mm)return arc_blank_reach(0)+arc_blank_reach(1);
    if(outline.empty())return 0.;
    double lo=dimension_dot(dimension_sub(outline.front(),midpoint),tangent),hi=lo;
    for(Point p:outline){
        const auto x=dimension_dot(dimension_sub(p,midpoint),tangent);
        lo=std::min(lo,x);hi=std::max(hi,x);
    }
    return hi-lo;
}

Layout prepare(std::span<const Line> lines,bool routing){
    require(!lines.empty());
    if(std::ranges::any_of(lines,[](const auto& l){return bool(l.spline);})){
        // A spline is a single continuous run. Its chord must never
        // participate in line intersections, mitres or branch drilling.
        require(routing&&lines.size()==1);
        const auto& line=lines.front();
        require(!line.spline->display.empty()&&line.spline->length>tolerance_mm);
        Layout g;
        g.lines.push_back(line);
        g.nodes={{line.a,Joint::Free,{0}},{line.b,Joint::Free,{0}}};
        g.stations={{0,1}};
        g.normal=line.spline->display.front().normal;
        g.independent=true;g.spatial=true;
        return g;
    }
    const auto mesh=truss::split_frame_paths(lines);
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
    // A single arc (including a semicircle) defines its plane exactly.
    for(const auto& l:lines)if(l.arc.sweep){best=l.arc.normal;break;}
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
    for(const auto& l:lines)if(l.arc.sweep&&norm(dimension_cross(g.normal,l.arc.normal))>angular)g.spatial=true;
    for(Point p:mesh.nodes)g.nodes.push_back(Node{p});
    for(const auto& edge:mesh.members){
        auto& stops=g.stations[ids.at(edge.source)];
        if(stops.empty())stops.push_back(edge.a);
        require(stops.back()==edge.a);
        stops.push_back(edge.b);
    }
    classify_joints(g,routing);
    return g;
}

void classify_joints(Layout& g,bool routing){
    const auto& lines=g.lines;
    const auto axis=direction(lines.front());
    for(auto& n:g.nodes)n=Node{n.location};
    std::vector<int> continuous(g.nodes.size());
    for(std::size_t i=0;i<lines.size();++i){
        if(g.inactive.contains(i))continue;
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
    g.independent=std::ranges::all_of(g.nodes,[](const auto& n){return n.sources.size()<=1;});
    require(!g.spatial||g.independent||routing);
    for(std::size_t i=0;i<g.nodes.size();++i){
        auto& n=g.nodes[i];
        n.station=i;
        if(n.sources.size()<=1)continue;
        if(std::ranges::any_of(n.sources,[&](auto j){return lines[j].arc.sweep!=0.;})){
            // Square, radial end faces meet exactly at a tangent transition.
            // Never silently cut an oblique intersection on a chord.
            // One continuous arch, a radial post and two flanking braces.
            // Retain the single authored rail and post. Both diagonals must
            // stop at the nearer of the post side and the circular seat.
            if(!routing&&continuous[i]==1&&n.sources.size()==4&&lines[*n.through].arc.sweep){
                const auto radial=dimension_unit(dimension_sub(lines[*n.through].arc.center,n.location));
                const auto across=dimension_cross(g.normal,radial);
                int left=0,right=0;
                for(auto j:n.sources)if(j!=*n.through&&!lines[j].arc.sweep){
                    const auto ray=dimension_scale(direction(lines[j]),g.stations[j].front()==i?1.:-1.);
                    if(dimension_dot(radial,ray)<=angular)continue;
                    const auto x=dimension_dot(across,ray);
                    if(std::abs(x)<=angular)n.crown_post=j;
                    else if(x>0.)++right;
                    else ++left;
                }
                if(n.crown_post&&left==1&&right==1){n.kind=Joint::Tee;continue;}
                n.crown_post.reset();
            }
            n.kind=Joint::Manual;n.through.reset();
            if(n.sources.size()==2&&!continuous[i]){
                const auto ray=[&](auto j){
                    const bool first=g.stations[j].front()==i;
                    return dimension_scale(path_tangent(lines[j],first?0.:1.),first?1.:-1.);
                };
                if(norm(dimension_add(ray(n.sources[0]),ray(n.sources[1])))<=angular)n.kind=Joint::Mitre;
            }else if(continuous[i]==int(n.sources.size()))n.kind=Joint::Free;
            if(n.kind==Joint::Manual&&n.sources.size()==2){
                auto a=n.sources[0],b=n.sources[1];
                if(lines[b].arc.sweep)std::swap(a,b);
                const auto& stops=g.stations[b];
                if(!lines[b].arc.sweep&&(stops.front()==i||stops.back()==i)){
                    // A through arch remains a single revolution, including
                    // when the approaching post is at its outer end.
                    n.kind=Joint::Tee;n.through=a;
                    if(!continuous[i])n.corner_arc=a;
                }
            }
            continue;
        }
        if(continuous[i]==1&&n.sources.size()==2)n.kind=Joint::Tee;
        else if(continuous[i]==1&&n.sources.size()==3){
            // The through member is one authored segment. Only the two
            // separately drawn branches end here. Never split the source.
            const auto across=dimension_cross(g.normal,direction(lines[*n.through]));
            double product=1.;
            for(auto j:n.sources)if(j!=*n.through)
                product*=dimension_dot(across,direction(lines[j]))*(g.stations[j].front()==i?1.:-1.);
            n.kind=product<0.?Joint::Cross:product>angular*angular?Joint::Vee:Joint::Manual;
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
        if(n.kind!=Joint::Tee&&n.kind!=Joint::Cross&&n.kind!=Joint::Vee)n.through.reset();
    }
    if(g.spatial&&!g.independent){
        // Multi-arm cuts and oblique arc contacts still need a common working plane.
        for(const auto& n:g.nodes)require(n.kind==Joint::Free||
            (n.kind==Joint::Mitre&&n.sources.size()==2&&!n.brace&&!n.corner_arc));
    }
}

bool can_extend(const Layout& g,const Node& n){
    if(g.spatial)return false;
    if(n.kind!=Joint::Mitre||n.sources.size()!=(n.brace?3u:2u))return false;
    if(g.lines[n.sources[0]].arc.sweep||g.lines[n.sources[1]].arc.sweep)return false;
    return norm(dimension_cross(direction(g.lines.at(n.sources[0])),direction(g.lines.at(n.sources[1]))))>angular;
}

namespace {
// Generalize the straight weighted mitre. Pair the two facing boundaries
// and the two outside boundaries. Their line/circle intersections define
// one common cutting plane, including the shift off the nominal station.
bool cut_arc_corner(const Layout& g,const Node& n,Member& arc,Member& post){
    const int a=arc.position.first==n.station?0:1,b=post.position.first==n.station?0:1;
    const auto& line=g.lines[arc.position.source];
    const auto radial=dimension_unit(dimension_sub(line.arc.center,n.location));
    const auto tangent=dimension_scale(path_tangent(line,a),a?-1.:1.);
    const auto ray=dimension_scale(post.tangent,b?-1.:1.);
    const auto dot=dimension_dot(radial,ray);
    if(std::abs(dot)<angular)return false;
    const double r=arc.bend_radius_mm,wa=.5*width(arc.settings),wb=.5*width(post.settings);
    if(r<=wa+tolerance_mm)return false;
    const auto side=std::copysign(1.,dimension_dot(post.transverse,tangent));
    Point hits[2];
    for(int i:{0,1}){
        const auto sign=i?1.:-1.;
        const auto v=side*wb*sign;
        const auto y=std::copysign(wa,dot)*sign;
        const auto d=r*dot;
        // Solve t^2 - 2*d*t + c = 0 for the local intersection.
        const auto c=2.*r*(y-v*dimension_dot(post.transverse,radial))+v*v-y*y;
        if(d*d-c<=tolerance_mm*tolerance_mm)return false;
        const auto t=c/(d+std::copysign(std::sqrt(d*d-c),d));
        hits[i]=shift(dimension_scale(post.transverse,v),ray,t);
    }
    const auto normal=dimension_unit(dimension_cross(g.normal,dimension_sub(hits[1],hits[0])));
    const auto u=dimension_dot(tangent,normal),v=dimension_dot(ray,normal);
    if(std::abs(u)<=angular||std::abs(v)<=angular||u*v>=0.)return false;
    const auto offset=dimension_dot(hits[0],normal);
    const auto intercept=[&](double cosine){
        return -offset/cosine-.5*n.gap_mm/std::abs(cosine);
    };
    post.slope[b]=dimension_dot(post.transverse,normal)/v;
    post.reach_mm[b]+=intercept(v);
    arc.slope[a]=dimension_dot(radial,normal)/u;
    arc.arc_mitre[a]=intercept(u)+arc.settings.correction_mm[a];
    const double station=arc.arc_reach(a,0.);
    if(!std::isfinite(station))return false;
    arc.reach_mm[a]=station;
    return true;
}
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
        const auto& line=g.lines[i];
        if(line.spline){
            const bool compatible=s.section.tube()&&s.height_offset_mm==0.&&
                s.correction_mm[0]==0.&&s.correction_mm[1]==0.&&!s.profile_gap_mm[0]&&!s.profile_gap_mm[1];
            const auto& samples=line.spline->display;
            const auto& mid=samples[samples.size()/2];
            const auto h=line.spline->length*.5;
            Member m{key,s,mid.point,mid.tangent,mid.normal,{},{h,h},{0.,0.}};
            m.endpoint_reach_mm=h;m.spline=line.spline;m.manual=!compatible;
            for(const auto& p:samples)m.outline.push_back(shift(p.point,p.normal,.5*s.width()));
            for(auto j=samples.rbegin();j!=samples.rend();++j)m.outline.push_back(shift(j->point,j->normal,-.5*s.width()));
            return {std::move(m)};
        }
        const auto t=path_tangent(line,.5);
        const auto h=line.arc.sweep?path_length(line)*.5:dimension_dot(dimension_sub(b,a),t)*.5;
        require(h>tolerance_mm*.5);
        // For independent spatial members a section needs a stable roll
        // direction independent of all other lines and the order of selection.
        const auto up=!g.spatial?g.normal:std::abs(t.z)<1.-angular?Point{0,0,1}:Point{0,1,0};
        // Keep incidence, mitres and the cutting list on the authored axes.
        // A height correction translates only this position, including both ends.
        auto midpoint=line.arc.sweep?truss::on_path(line.a,line.b,line.arc,.5):shift(a,t,h);
        auto across=dimension_unit(dimension_cross(line.arc.sweep?line.arc.normal:up,t));
        if(line.arc.sweep)across=dimension_unit(dimension_sub(line.arc.center,midpoint));
        if(s.height_offset_mm!=0.){
            const auto normal=g.lines[i].sketch_normal;
            require(std::abs(norm(normal)-1.)<angular&&std::abs(dimension_dot(normal,t))<angular);
            midpoint=shift(midpoint,normal,s.height_offset_mm);
        }
        members.push_back({key,s,midpoint,t,across,{},{h,h},{0.,0.}});
        members.back().endpoint_reach_mm=h;
        if(g.spatial&&!g.independent&&!s.section.tube())members.back().manual=true;
        if(line.arc.sweep)members.back().bend_radius_mm=norm(dimension_sub(line.a,line.arc.center));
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
            if(node.kind==Joint::Free||g.inactive.contains(key.source))continue;
            if(node.kind==Joint::Manual){m.manual=true;continue;}
            if(node.corner_arc&&node.kind==Joint::Mitre)continue;
            const auto clip_end=[&](Member::EndPlane a,Member::EndPlane b){
                if(a.reach>b.reach)std::swap(a,b);
                m.reach_mm[end]=a.reach;m.slope[end]=a.slope;
                if(b.reach-a.reach<half*std::abs(b.slope-a.slope)-tolerance_mm)m.second_cut[end]=b;
            };
            const auto tube_contact=[&](std::size_t source,double gap){
                const auto& rail=members[source];
                if(!m.settings.section.tube()||!rail.settings.section.tube()||rail.bend_radius_mm)return false;
                const auto c=dimension_dot(inward,rail.transverse);
                if(std::abs(c)<=angular)return false;
                m.saddles[end].push_back({.5*width(rail.settings)+gap,dimension_dot(m.transverse,rail.transverse)/c});
                if(node.kind==Joint::Tee&&node.through==source)
                    m.tees[end]=Member::Tee{source,node.location};
                return true;
            };
            const auto section_contact=[&](std::size_t source){
                // X points from the support axis into the approaching stock.
                // Y follows frame depth, Z runs along the support.
                const auto& rail=members[source];
                const auto across=rail.bend_radius_mm?
                    dimension_unit(dimension_sub(g.lines[source].arc.center,node.location)):rail.transverse;
                const auto c=dimension_dot(inward,across);
                if(std::abs(c)<=angular){
                    m.manual=true;
                    return Member::EndPlane{m.reach_mm[end],0.};
                }
                const auto depth=dimension_cross(m.tangent,m.transverse);
                const auto rail_depth=dimension_cross(rail.tangent,rail.transverse);
                const auto slope=dimension_dot(m.transverse,across)/c;
                m.copes[end].push_back({rail.settings.section,rail.settings.angle(),slope,
                    *m.settings.profile_gap_mm[end],dimension_dot(dimension_sub(rail.midpoint,m.midpoint),depth),
                    rail.bend_radius_mm,std::copysign(1.,c),std::copysign(1.,dimension_dot(depth,rail_depth))});
                return Member::EndPlane{m.reach_mm[end],slope};
            };
            // Equal normalized distances to the two axes give a single
            // common plane for unequal sections, regardless of line order.
            const auto mitre_plane=[&](const Member& peer){
                const auto ray=dimension_scale(peer.tangent,peer.position.first==id?1.:-1.);
                const auto weighted=dimension_add(dimension_scale(inward,width(peer.settings)),
                                                  dimension_scale(ray,2.*half));
                if(g.spatial){
                    const auto bend=dimension_cross(inward,ray);
                    if(norm(bend)<=angular)return inward;
                    return dimension_unit(dimension_cross(dimension_unit(bend),weighted));
                }
                return norm(weighted)<=angular*half?inward:dimension_unit(dimension_cross(g.normal,weighted));
            };
            if(node.kind==Joint::Vee){
                const auto& rail=members[*node.through];
                const auto j=*std::ranges::find_if(node.sources,[&](auto i){return i!=key.source&&i!=*node.through;});
                const auto plane=mitre_plane(members[j]);
                const auto a=dimension_dot(inward,rail.transverse),b=dimension_dot(inward,plane);
                if(std::abs(a)<=angular||std::abs(b)<=angular){m.manual=true;continue;}
                const auto h=m.reach_mm[end];
                const Member::EndPlane divider{h-.5*node.gap_mm/std::abs(b),dimension_dot(m.transverse,plane)/b};
                if(m.settings.profile_gap_mm[end]){
                    clip_end(section_contact(*node.through),divider);
                    m.copes[end].front().axial_offset=h-m.reach_mm[end];
                }else{
                    const auto clearance=tube_contact(*node.through,node.gap_mm)?0.:.5*width(rail.settings)+node.gap_mm;
                    clip_end({h-clearance/std::abs(a),dimension_dot(m.transverse,rail.transverse)/a},divider);
                }
                continue;
            }
            if(node.kind==Joint::Radial){
                const auto count=node.sources.size();
                const auto j=std::size_t(std::ranges::find(node.sources,key.source)-node.sources.begin());
                // Two collinear half-rails of the same diameter share one
                // cylindrical support. Keep the two original square ends.
                if(count==3&&std::ranges::all_of(node.sources,[&](auto i){return members[i].settings.section.tube();})){
                    const auto opposite=[&](std::size_t a,std::size_t b){
                        return norm(dimension_cross(members[a].tangent,members[b].tangent))<=angular&&
                            std::abs(width(members[a].settings)-width(members[b].settings))<=tolerance_mm;
                    };
                    const auto a=node.sources[(j+1)%count],b=node.sources[(j+2)%count];
                    if(opposite(key.source,a)||opposite(key.source,b)){
                        m.reach_mm[end]-=.5*node.gap_mm;
                        continue;
                    }
                    if(opposite(a,b)&&tube_contact(a,node.gap_mm)){
                        m.slope[end]=m.saddles[end].front().slope;
                        continue;
                    }
                }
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
                if(m.settings.profile_gap_mm[end]){
                    // Bound the blank at both axes, then remove each actual
                    // section. Keep a deterministic order for editable features.
                    const auto first=section_contact(node.sources[0]);
                    const auto second=section_contact(node.sources[1]);
                    clip_end(first,second);
                    continue;
                }
                if(m.settings.section.tube()&&members[node.sources[0]].settings.section.tube()&&
                   members[node.sources[1]].settings.section.tube()){
                    if(!tube_contact(node.sources[0],node.brace_gap_mm)||!tube_contact(node.sources[1],node.brace_gap_mm)){
                        m.manual=true;continue;
                    }
                    const auto h=m.reach_mm[end];
                    clip_end({h,m.saddles[end][0].slope},{h,m.saddles[end][1].slope});
                    continue;
                }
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
            if((node.through||node.extended==other)&&other!=key.source&&m.settings.profile_gap_mm[end]){
                m.slope[end]=section_contact(other).slope;
                if(m.copes[end].empty()||!peer.bend_radius_mm)continue;
            }
            if(node.through&&peer.bend_radius_mm){
                if(*node.through==key.source)continue;
                const auto delta=dimension_sub(g.lines[other].arc.center,node.location);
                const double c=dimension_dot(delta,inward),y=dimension_dot(delta,m.transverse);
                const double side=std::copysign(1.,c);
                const double r=peer.bend_radius_mm-side*(.5*width(peer.settings)+m.settings.profile_gap_mm[end].value_or(node.gap_mm));
                // The selected circular branch must cover the whole section.
                if(r<=std::abs(y)+half+tolerance_mm||std::abs(c)<=tolerance_mm){m.manual=true;continue;}
                const Member::EndCircle cut{m.reach_mm[end]-c,y,r,side};
                if(node.crown_post&&key.source!=*node.crown_post){
                    const auto& post=members[*node.crown_post];
                    const double cosine=dimension_dot(inward,post.transverse);
                    if(std::abs(cosine)<=angular||!m.copes[end].empty()||post.settings.section.tube()){
                        m.manual=true;continue;
                    }
                    const auto h=m.reach_mm[end]-(.5*width(post.settings)+node.gap_mm)/std::abs(cosine);
                    const auto slope=dimension_dot(m.transverse,post.transverse)/cosine;
                    // Inside the arch the circular reach is concave. A plane
                    // below both ends is therefore sufficient on its own.
                    if(h-half*slope<=cut.reach(-half)&&h+half*slope<=cut.reach(half)){
                        m.reach_mm[end]=h;m.slope[end]=slope;continue;
                    }
                    const auto y0=std::clamp(cut.across-slope*r/std::hypot(1.,slope),-half,half);
                    if(h+slope*y0<cut.reach(y0)-tolerance_mm)
                        m.second_cut[end]=Member::EndPlane{h,slope};
                }
                if(m.copes[end].empty()){
                    m.circular_cut[end]=cut;
                    m.reach_mm[end]=m.rim_reach(end,0.,0.);
                }
                const auto& stops=g.stations[other];
                if(id==stops.front()||id==stops.back()){
                    // Cover the outermost post corner at a terminal support.
                    const int rail_end=id==stops.front()?0:1;
                    const auto ray=dimension_scale(path_tangent(g.lines[other],rail_end),rail_end?1.:-1.);
                    const auto radial=dimension_unit(dimension_scale(delta,-1.));
                    double overhang=0.;
                    for(double v:{-half,half}){
                        const auto d=shift(shift(dimension_scale(delta,-1.),m.transverse,v),inward,
                            m.endpoint_reach_mm-cut.reach(v));
                        overhang=std::max(overhang,std::atan2(dimension_dot(d,ray),dimension_dot(d,radial)));
                    }
                    members[other].reach_mm[rail_end]+=peer.bend_radius_mm*overhang;
                }
                continue;
            }
            if(m.bend_radius_mm||peer.bend_radius_mm){
                m.reach_mm[end]-=.5*node.gap_mm;
                continue;
            }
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
                plane=mitre_plane(peer);
                clearance=node.gap_mm*.5;
            }else{
                require(node.through==other);
                plane=peer.transverse;
                clearance=.5*width(peer.settings)+node.gap_mm;
            }
            double cosine=dimension_dot(inward,plane);
            if(std::abs(cosine)<=angular){m.manual=true;continue;}
            if(cosine<0.){plane=dimension_scale(plane,-1.);cosine=-cosine;}
            if((node.through||(node.extended&&*node.extended!=key.source))&&tube_contact(other,node.gap_mm))
                clearance=0.;
            m.reach_mm[end]-=clearance/cosine;
            m.slope[end]=dimension_dot(plane,m.transverse)/cosine;
            if(g.spatial){
                const double depth=dimension_dot(plane,dimension_cross(m.tangent,m.transverse))/cosine;
                if(std::abs(depth)>angular){
                    m.cut_azimuth[end]=std::atan2(depth,m.slope[end]);
                    m.slope[end]=std::hypot(m.slope[end],depth);
                }
            }
        }
    }
    for(const auto& n:g.nodes)if(n.corner_arc&&n.kind==Joint::Mitre){
        auto& arc=members[*n.corner_arc];
        auto& post=members[n.sources[n.sources[0]==*n.corner_arc?1:0]];
        if(!cut_arc_corner(g,n,arc,post))arc.manual=post.manual=true;
    }
    for(auto& m:members){
        const double half=.5*width(m.settings);
        if(m.bend_radius_mm){
            // A radial blank must cover both extreme intersections. Allow
            // room for the subtractive tool without passing a full turn.
            if(m.bend_radius_mm<=half+tolerance_mm){m.manual=true;continue;}
            for(int e:{0,1})if(m.arc_mitre[e]){
                const double margin=m.arc_cut_margin(e);
                if(margin<=tolerance_mm){m.manual=true;continue;}
                const double other=m.arc_blank_reach(1-e)+(m.arc_mitre[1-e]?m.arc_cut_margin(1-e):0.);
                for(double y:{-half-margin,half+margin}){
                    const auto h=m.arc_reach(e,y);
                    if(!std::isfinite(h)||h<=tolerance_mm||
                       h+margin+other>=2.*std::numbers::pi*m.bend_radius_mm)m.manual=true;
                }
            }
            if(m.manual||m.blank_mm()>=2.*std::numbers::pi*m.bend_radius_mm-tolerance_mm){
                m.manual=true;continue;
            }
        }
        if(g.spatial&&!g.independent&&!m.bend_radius_mm){
            // Exact axial extrema of the two circular rims. The shortest wall
            // follows the vector sum of the slopes, even on a twisted span.
            const auto gradient=[&](int e){
                return dimension_add(dimension_scale(m.transverse,std::cos(m.cut_azimuth[e])),
                    dimension_scale(dimension_cross(m.tangent,m.transverse),std::sin(m.cut_azimuth[e])));
            };
            const auto sum=dimension_add(dimension_scale(gradient(0),m.slope[0]),dimension_scale(gradient(1),m.slope[1]));
            if(m.span_mm()-half*norm(sum)<=tolerance_mm)m.manual=true;
            for(int j:{0,1,2,3}){
                const int e=j==1||j==2;
                const auto y=j<2?-half:half;
                const auto reach=m.reach_mm[e]+m.slope[e]*y;
                m.outline.push_back(shift(shift(m.midpoint,gradient(e),y),m.tangent,e?reach:-reach));
            }
            continue;
        }
        // The valid lateral interval is where the two bounds are ordered.
        // Both planes may pass the source Sketch, even on the same side.
        const double slope=m.bend_radius_mm?0.:m.slope[0]+m.slope[1];
        const double left=m.span_mm()-half*slope,right=m.span_mm()+half*slope;
        require(std::isfinite(left)&&std::isfinite(right));
        // A straight, square-ended blank is made by two positive, independent
        // extrusions. Never silently lengthen it if a correction passed zero.
        const bool square=m.bend_radius_mm||(m.slope[0]==0.&&m.slope[1]==0.);
        if(std::max(left,right)<=tolerance_mm||
           (square&&std::min(m.reach_mm[0],m.reach_mm[1])<=tolerance_mm)){
            m.manual=true;continue;
        }
        if(const double radius=m.bend_radius_mm){
            // Sample each circular boundary between its own exact cuts.
            const auto center=shift(m.midpoint,m.transverse,radius);
            const auto steps=std::max(2,int(std::ceil(m.span_mm()/radius*90./std::numbers::pi)));
            for(double r:{radius+half,radius-half})for(int j=0;j<=steps;++j){
                const auto u=double(r>radius?j:steps-j)/steps;
                const auto angle=std::lerp(-m.arc_reach(0,radius-r),m.arc_reach(1,radius-r),u)/radius;
                m.outline.push_back(shift(shift(center,m.transverse,-r*std::cos(angle)),m.tangent,r*std::sin(angle)));
            }
            continue;
        }
        if(m.circular_cut[0]||m.circular_cut[1]){
            // Include the exact axial extremum for blank length. Intermediate
            // points serve only the preview. The Part uses a native circle arc.
            for(int e:{1,0}){
                const auto& cut=m.circular_cut[e];
                std::vector<double> samples{-half,half};
                if(cut){
                    if(std::abs(cut->across)<half)samples.push_back(cut->across);
                    if(const auto& plane=m.second_cut[e]){
                        // Exact line/circle breakpoints for the preview outline.
                        const double h=plane->reach+plane->slope*cut->across-cut->axial;
                        const double q=1.+plane->slope*plane->slope;
                        const double delta=std::sqrt(std::max(0.,q*cut->radius*cut->radius-h*h));
                        for(double d:{-delta,delta}){
                            const double y=cut->across+(d-plane->slope*h)/q;
                            if(std::abs(y)<half&&std::abs(cut->reach(y)-plane->reach-plane->slope*y)<tolerance_mm)
                                samples.push_back(y);
                        }
                    }
                    for(int i=1;i<8;++i)samples.push_back(std::lerp(-half,half,i/8.));
                }else if(const auto& plane=m.second_cut[e]){
                    const auto y=(plane->reach-m.reach_mm[e])/(m.slope[e]-plane->slope);
                    if(std::abs(y)<half)samples.push_back(y);
                }
                std::ranges::sort(samples);
                samples.erase(std::unique(samples.begin(),samples.end()),samples.end());
                if(!e)std::ranges::reverse(samples);
                for(double y:samples){
                    const double reach=m.rim_reach(e,y,0.);
                    if(reach<=tolerance_mm)m.manual=true;
                    m.outline.push_back(shift(shift(m.midpoint,m.transverse,y),m.tangent,e?reach:-reach));
                }
            }
            continue;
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
    const int end=m.position.first==n.station?0:1;
    require(!end||m.position.last==n.station);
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

std::optional<Match> match(const Member& a,const Member& b,int orientation){
    if(a.manual||b.manual||a.settings.section.stock!=b.settings.section.stock||
       a.settings.section.width_mm!=b.settings.section.width_mm||
       a.settings.section.height_mm!=b.settings.section.height_mm||
       std::abs(a.span_mm()-b.span_mm())>tolerance_mm)return {};
    if(a.saddles!=b.saddles||a.copes!=b.copes||a.arc_mitre!=b.arc_mitre)return {};
    if(orientation>1&&(a.bend_radius_mm||a.circular_cut[0]||a.circular_cut[1]||a.has_copes()||
                         !a.saddles[0].empty()||!a.saddles[1].empty()))return {};
    if(a.settings.roll_degrees||b.settings.roll_degrees||a.has_copes()){
        if(a.settings.angle()!=b.settings.angle()||a.slope!=b.slope||a.second_cut!=b.second_cut||
           a.circular_cut!=b.circular_cut||a.reach_mm!=b.reach_mm||a.bend_radius_mm!=b.bend_radius_mm)return {};
        if(orientation>1){
            if(a.slope[0]||a.slope[1]||a.second_cut[0]||a.second_cut[1])return {};
            return Match::from_orientation(orientation);
        }
        return Match{};
    }
    if(!a.saddles[0].empty()||!a.saddles[1].empty()||
       a.circular_cut[0]||a.circular_cut[1]||b.circular_cut[0]||b.circular_cut[1]){
        if(a.circular_cut!=b.circular_cut||a.second_cut!=b.second_cut||a.reach_mm!=b.reach_mm||a.slope!=b.slope||
           a.settings.quarter_turn!=b.settings.quarter_turn)return {};
        return Match{};
    }
    if(a.bend_radius_mm||b.bend_radius_mm){
        // Reuse only identical revolutions about the same local axis.
        if(a.bend_radius_mm!=b.bend_radius_mm||a.settings.quarter_turn!=b.settings.quarter_turn||
           a.reach_mm!=b.reach_mm||a.slope!=b.slope)return {};
        return Match{};
    }
    // A rotated square envelope does not imply a rotated square profile.
    // Avoid reversing the flange or web of a section with a handed cut.
    const auto& stock=a.settings.section.stock;
    const bool asymmetric=stock.starts_with("EA ")||stock.starts_with("UA ")||
        stock.starts_with("UPN ")||stock.starts_with("UPE ")||stock.starts_with("T ");
    if(asymmetric&&a.settings.quarter_turn!=b.settings.quarter_turn)return {};
    // All transforms are proper rotations in 3D. A width flip also flips
    // the height direction. Different roll is harmless for square cuts.
    const bool turn=a.settings.quarter_turn!=b.settings.quarter_turn &&
        (a.settings.section.width_mm!=a.settings.section.height_mm||stock.starts_with("HE"));
    for(bool reverse:{false,true})for(bool flip:{false,true}){
        if(orientation&&Match{reverse,flip}.orientation()!=orientation)continue;
        if(asymmetric&&(reverse||flip))continue;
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
