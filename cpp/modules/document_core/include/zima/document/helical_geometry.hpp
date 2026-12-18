#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/helical_base_curve.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <set>
#include <stdexcept>

namespace zima::document::helical_geometry {
using V = kernel::Vec3;
using P = std::array<double,2>;
inline V add(V a,V b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline V mul(V a,double s) { return {a.x*s,a.y*s,a.z*s}; }
inline V sub(V a,V b) { return add(a,mul(b,-1)); }
inline double dot(V a,V b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline V cross(V a,V b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline double norm(V a) { return std::sqrt(dot(a,a)); }
inline V unit(V a) { const auto n=norm(a); if (!std::isfinite(n)||n<1e-12) throw std::runtime_error("Neurčitý směr Helical Sweepu"); return mul(a,1/n); }
inline double distance(P a,P b) { return std::hypot(a[0]-b[0],a[1]-b[1]); }
struct Curve { std::string id; P start,end; std::function<P(double)> at; std::string start_point_id,end_point_id; };
inline P point(const sketcher::Sketch& s,const std::string& id) {
    const auto* p=s.find_point(id); if (!p) throw std::runtime_error("Chybějící bod vodicí skici"); return {p->x,p->y};
}
// Evaluates the same clamped B-spline / interpolating Catmull-Rom convention
// used by Sketcher. No kernel or viewer tessellation participates in the law.
inline P spline_at(const std::vector<P>& p,unsigned degree,bool interpolating,double u) {
    const auto n=p.size();
    if (n<degree+1 || degree<1) throw std::runtime_error("Neplatná spline vodicí skici");
    if (interpolating) {
        const auto i=std::min(n-2,static_cast<std::size_t>(u*(n-1)));
        const double t=u*(n-1)-i;
        const auto a=p[i?i-1:0],b=p[i],c=p[i+1],d=p[std::min(n-1,i+2)]; P r{};
        for (int k=0;k<2;++k) r[k]=.5*(2*b[k]+(-a[k]+c[k])*t+(2*a[k]-5*b[k]+4*c[k]-d[k])*t*t+(-a[k]+3*b[k]-3*c[k]+d[k])*t*t*t);
        return r;
    }
    std::vector<double> knots(n+degree+1,1);
    for (unsigned j=0;j<=degree;++j) knots[j]=0;
    for (std::size_t j=degree+1;j<n;++j) knots[j]=double(j-degree)/(n-degree);
    std::size_t span=n-1;
    if(u<1) for(std::size_t j=degree;j<n;++j) if(u>=knots[j]&&u<knots[j+1]) {span=j;break;}
    std::vector<P> d(degree+1);for(unsigned j=0;j<=degree;++j)d[j]=p[span-degree+j];
    for(unsigned r=1;r<=degree;++r)for(unsigned j=degree;j>=r;--j){
        const auto i=span-degree+j; const auto den=knots[i+degree-r+1]-knots[i];
        const double a=den>0?(u-knots[i])/den:0;
        for(int k=0;k<2;++k)d[j][k]=(1-a)*d[j-1][k]+a*d[j][k];
    }
    return d[degree];
}
inline std::vector<Curve> guide_curves(const sketcher::Sketch& source,P start,bool require_origin=true,bool allow_closed=false,
        const std::vector<std::string>* open_start_preferences=nullptr) {
    auto s=source.evaluated_profile_sketch(); std::vector<Curve> unordered;
    for(const auto& l:s.segments) if(!l.construction) {
        auto a=point(s,l.first_point_id),b=point(s,l.second_point_id);
        unordered.push_back({l.id,a,b,[a,b](double u){return P{a[0]+u*(b[0]-a[0]),a[1]+u*(b[1]-a[1])};},l.first_point_id,l.second_point_id});
    }
    for(const auto& a:s.arcs) if(!a.construction) {
        auto c=point(s,a.center_point_id); const auto r=a.radius,t=a.start_angle;
        double sweep=a.end_angle-t; while(sweep<=0)sweep+=2*std::numbers::pi;
        const auto at=[c,r,t,sweep](double u){return P{c[0]+r*std::cos(t+u*sweep),c[1]+r*std::sin(t+u*sweep)};};
        unordered.push_back({a.id,at(0),at(1),at,a.start_point_id,a.end_point_id});
    }
    for(const auto& a:s.elliptical_arcs) if(!a.construction) {
        auto c=point(s,a.center_point_id); const double rot=a.rotation;
        double sweep=a.end_parameter-a.start_parameter;
        if(a.reversed) {while(sweep>=0)sweep-=2*std::numbers::pi;}
        else {while(sweep<=0)sweep+=2*std::numbers::pi;}
        const auto at=[a,c,rot,sweep](double u){double t=a.start_parameter+u*sweep,x=a.major_radius*std::cos(t),y=a.minor_radius*std::sin(t);return P{c[0]+x*std::cos(rot)-y*std::sin(rot),c[1]+x*std::sin(rot)+y*std::cos(rot)};};
        unordered.push_back({a.id,at(0),at(1),at,a.start_point_id,a.end_point_id});
    }
    for(const auto& b:s.bsplines) if(!b.construction) {
        if(b.closed)throw std::runtime_error("Vodicí křivka musí být otevřená");
        std::vector<P> pts;for(const auto& id:b.control_point_ids)pts.push_back(point(s,id));
        const auto at=[pts,b](double u){
            if (!b.knots.empty()) {
                zima::kernel::BSplineGeometry curve{b.degree,{},b.knots,b.weights};
                for (const auto& p:pts) curve.poles.push_back({p[0],p[1],0});
                const auto p=zima::kernel::bspline_value(curve,u);return P{p.x,p.y};
            }
            return spline_at(pts,b.degree,b.interpolating,u);
        };
        unordered.push_back({b.id,at(0),at(1),at,b.control_point_ids.front(),b.control_point_ids.back()});
    }
    if(std::ranges::any_of(s.circles,[](auto& c){return !c.construction;})||
       std::ranges::any_of(s.ellipses,[](auto& c){return !c.construction;})||!s.texts.empty())
        throw std::runtime_error("Vodicí skica musí obsahovat jedinou otevřenou dráhu");
    bool closed=false;
    if(allow_closed && !unordered.empty()) {
        closed=true;
        for(const auto& curve:unordered) for(const auto endpoint:{curve.start,curve.end}) {
            unsigned degree=0;
            for(const auto& other:unordered) {
                degree+=distance(endpoint,other.start)<1e-7;
                degree+=distance(endpoint,other.end)<1e-7;
            }
            if(degree!=2)closed=false;
        }
        // Closed paths have no distinguished endpoint. Keep the authored first
        // curve as the seam when the Sketch Origin is not a path vertex.
        if(closed && std::ranges::none_of(unordered,[&](const Curve& curve){
            return distance(start,curve.start)<1e-7 || distance(start,curve.end)<1e-7;
        }))start=unordered.front().start;
    }
    if(open_start_preferences&&!closed&&!unordered.empty()) {
        // A planar Sweep may start anywhere in its Sketch. Reuse an authored
        // outgoing endpoint profile to keep its direction through coordinate
        // edits; otherwise retain the supplied endpoint or authored curve order.
        std::vector<std::pair<P,std::string>> ends;
        for(const auto& curve:unordered)for(const bool last:{false,true}) {
            const auto p=last?curve.end:curve.start;unsigned degree=0;
            for(const auto& other:unordered) {
                degree+=distance(p,other.start)<1e-7;
                degree+=distance(p,other.end)<1e-7;
            }
            if(degree==1)ends.emplace_back(p,last?curve.end_point_id:curve.start_point_id);
            else if(degree!=2)throw std::runtime_error("Vodicí dráha se větví nebo má neplatné spojení");
        }
        if(ends.size()!=2)throw std::runtime_error("Vodicí dráha není souvislá");
        // Point storage follows native authoring order. Coordinate changes must
        // never select a different start merely because it reaches (0,0).
        auto selected=ends.end();
        for(const auto& point:s.points) {
            selected=std::ranges::find_if(ends,[&](const auto& end){return end.second==point.id;});
            if(selected!=ends.end())break;
        }
        for(const auto& id:*open_start_preferences) {
            const auto preferred=std::ranges::find_if(ends,[&](const auto& end){return end.second==id;});
            if(preferred!=ends.end()){selected=preferred;break;}
        }
        start=(selected==ends.end()?ends.front():*selected).first;
    }
    P cursor=start;
    if(require_origin&&!closed&&distance(cursor,{0,0})>1e-7)throw std::runtime_error("Vodicí křivka musí začínat v počátku skici");
    std::vector<Curve> ordered;
    while(!unordered.empty()) {
        std::size_t found=unordered.size();bool reverse=false;
        for(std::size_t i=0;i<unordered.size();++i) {
            bool a=distance(cursor,unordered[i].start)<1e-7,b=distance(cursor,unordered[i].end)<1e-7;
            if(a||b){
                if(a==b || (found!=unordered.size() && !(closed&&ordered.empty())))
                    throw std::runtime_error("Vodicí dráha se větví nebo má neplatné spojení");
                if(found==unordered.size()){found=i;reverse=b;}
            }
        }
        if(found==unordered.size())throw std::runtime_error("Vodicí dráha není souvislá");
        auto c=unordered[found];unordered.erase(unordered.begin()+found);
        if(reverse){std::swap(c.start,c.end);std::swap(c.start_point_id,c.end_point_id);c.at=[at=c.at](double u){return at(1-u);};}
        ordered.push_back(c);cursor=c.end;
    }
    if(ordered.empty()||(!closed&&distance(cursor,start)<1e-7))throw std::runtime_error("Chybí otevřená vodicí dráha");
    return ordered;
}
inline std::vector<Curve> guide_curves(const sketcher::Sketch& source,const std::string& start_id,bool require_origin=true) {
    return guide_curves(source,point(source,start_id),require_origin);
}
// Accept an explicit edit of the owned radial guide. Erasing and redrawing its
// first curve can replace the private initial point; adopt the new native
// endpoint only when the authored guide defines one unambiguous path from (0,0).
// Evaluation itself must never repair a missing reference by coordinate lookup.
inline void accept_guide_sketch(HistoryContainer& container,const sketcher::Sketch& guide) {
    if(!guide.find_point(container.helical.guide_start_point_id)) {
        try {
            const auto curves=guide_curves(guide,P{0,0});
            const auto& initial=curves.front().start_point_id;
            if(guide.find_point(initial))container.helical.guide_start_point_id=initial;
        } catch(const std::exception&) {
            // Incomplete edits remain repairable. Keep their unresolved reference
            // and the section's last valid frame until a valid guide is supplied.
        }
    }
    container.helical.sketches[1]=guide.serialized();
}
struct Path {
    V origin,radial,axis,azimuth;
    double radius{},pitch{}; bool left{};
    std::optional<BaseContour> contour;
    V base_x,base_y;
    double start_station{};
    std::vector<Curve> curves;
    struct PlanarPiece {
        std::string id;
        double turns;
        std::function<std::pair<V,V>(double)> evaluate;
    };
    std::vector<PlanarPiece> planar;
    std::size_t count()const{return planar.empty()?curves.size():planar.size();}
    const std::string& id(std::size_t i)const{return planar.empty()?curves[i].id:planar[i].id;}
    double turns(std::size_t i,double a,double b)const{
        if(!planar.empty())return planar[i].turns*(b-a);
        return std::abs(curves[i].at(b)[1]-curves[i].at(a)[1])/pitch;
    }
    V from_base(V p)const{return add(mul(base_x,p.x),mul(base_y,p.y));}
    V at(std::size_t i,double u) const {
        if(!planar.empty())return planar[i].evaluate(u).first;
        const auto q=curves[i].at(u);double r=radius+q[0],a=(left?-1:1)*2*std::numbers::pi*q[1]/pitch;
        if(contour) {
            const auto p=contour->at(start_station+(left?-1:1)*contour->length()*q[1]/pitch).first;
            return add(origin,add(mul(axis,q[1]),mul(from_base(sub(p,contour->center())),r/radius)));
        }
        return add(origin,add(mul(axis,q[1]),mul(add(mul(radial,std::cos(a)),mul(azimuth,std::sin(a))),r)));
    }
    V derivative(std::size_t i,double u) const {
        if(!planar.empty())return planar[i].evaluate(u).second;
        const double h=1e-5; // fourth-order interior / one-sided boundary derivative
        if(contour) {
            // Differentiate the authored radial law separately from the exact
            // orbit tangent. Never difference across a line/arc curvature join.
            const auto law=[&](double v){const auto q=curves[i].at(v);return V{q[0],q[1],0};};
            V d;
            if(u<2*h)d=mul(add(add(mul(law(u),-25),mul(law(u+h),48)),add(add(mul(law(u+2*h),-36),mul(law(u+3*h),16)),mul(law(u+4*h),-3))),1/(12*h));
            else if(u>1-2*h)d=mul(add(add(mul(law(u),25),mul(law(u-h),-48)),add(add(mul(law(u-2*h),36),mul(law(u-3*h),-16)),mul(law(u-4*h),3))),1/(12*h));
            else d=mul(add(sub(law(u-2*h),law(u+2*h)),mul(sub(law(u+h),law(u-h)),8)),1/(12*h));
            const auto q=curves[i].at(u);
            const auto [p,t]=contour->at(start_station+(left?-1:1)*contour->length()*q[1]/pitch);
            return add(mul(axis,d.y),from_base(add(mul(sub(p,contour->center()),d.x/radius),
                mul(t,(left?-1:1)*contour->length()*d.y/pitch*(radius+q[0])/radius))));
        }
        if(u<2*h)return mul(add(add(mul(at(i,u),-25),mul(at(i,u+h),48)),add(add(mul(at(i,u+2*h),-36),mul(at(i,u+3*h),16)),mul(at(i,u+4*h),-3))),1/(12*h));
        if(u>1-2*h)return mul(add(add(mul(at(i,u),25),mul(at(i,u-h),-48)),add(add(mul(at(i,u-2*h),36),mul(at(i,u-3*h),-16)),mul(at(i,u-4*h),3))),1/(12*h));
        return mul(add(sub(at(i,u-2*h),at(i,u+2*h)),mul(sub(at(i,u+h),at(i,u-h)),8)),1/(12*h));
    }
    std::vector<double> intervals(std::size_t i)const {
        std::vector<double> result{0.,1.};if(!contour)return result;
        const auto& curve=curves[i];const double y0=curve.start[1],y1=curve.end[1],sign=left?-1.:1.;
        const double a=start_station/contour->length()+sign*y0/pitch,b=start_station/contour->length()+sign*y1/pitch;
        for(double station:contour->boundaries()) {
            const double fraction=station/contour->length();
            for(int turn=static_cast<int>(std::floor(std::min(a,b)-fraction));turn<=static_cast<int>(std::ceil(std::max(a,b)-fraction));++turn) {
                const double height=sign*pitch*(turn+fraction-start_station/contour->length());
                if(height<=std::min(y0,y1)+1e-10||height>=std::max(y0,y1)-1e-10)continue;
                double lo=0,hi=1;
                for(int j=0;j<52;++j){const double mid=(lo+hi)*.5;if((curve.at(mid)[1]<height)==(y1>y0))lo=mid;else hi=mid;}
                result.push_back((lo+hi)*.5);
            }
        }
        std::sort(result.begin(),result.end());
        result.erase(std::unique(result.begin(),result.end(),[](double a,double b){return std::abs(a-b)<1e-12;}),result.end());return result;
    }
};
inline void flat_spiral(Path& path,const FlatSpiralParameters& parameters,const std::string& owner) {
    const auto [turns,inner,outer,bend]=parameters;
    if(!std::isfinite(turns)||turns<=0||turns>1000||!std::isfinite(inner)||inner<0||
       !std::isfinite(outer)||outer<0||!std::isfinite(bend)||bend<=0)
        throw std::runtime_error("Invalid flat spiral dimensions.");
    const auto origin=path.origin,axis=path.axis,x=path.radial,y=path.azimuth;
    const double r0=path.radius,dr=path.pitch*turns,sign=path.left?-1.:1.;
    const double angle=sign*2*std::numbers::pi*turns;
    const auto radial=[=](double u){return add(mul(x,std::cos(angle*u)),mul(y,std::sin(angle*u)));};
    const auto coil=[=](double u){
        const auto e=radial(u);
        const double r=r0+dr*u;
        return std::pair{add(origin,mul(e,r)),add(mul(e,dr),mul(cross(axis,e),angle*r))};
    };
    // Both arms point radially outwards along the path. Circular returns
    // meet the actual Archimedean tangent, including its radial component.
    const auto arm=[&](bool first,double length){
        if(length==0)return;
        const double u=first?0.:1.;
        const auto [end,d]=coil(u);
        const double sweep=(first?sign:-sign)*std::atan2(r0+dr*u,path.pitch/(2*std::numbers::pi));
        const auto offset=mul(cross(axis,unit(d)),(first?-sign:sign)*bend);
        const auto center=sub(end,offset);
        const auto arc=[=](double t){
            const double a=(t-(first?1.:0.))*sweep;
            const auto v=add(mul(offset,std::cos(a)),mul(cross(axis,offset),std::sin(a)));
            return std::pair{add(center,v),mul(cross(axis,v),sweep)};
        };
        const auto joint=arc(u).first,delta=mul(radial(u),length);
        const auto line=[=](double t){return std::pair{add(joint,mul(delta,t-(first?1.:0.))),delta};};
        const auto prefix=owner+(first?":inner":":outer");
        if(first)path.planar.push_back({prefix+":leg",0.,line});
        path.planar.push_back({prefix+":bend",std::abs(sweep)/(2*std::numbers::pi),arc});
        if(!first)path.planar.push_back({prefix+":leg",0.,line});
    };
    arm(true,inner);
    path.planar.push_back({owner+":spiral",turns,coil});
    arm(false,outer);
}
inline Path path(const HistoryContainer& c,bool require_guide=true) {
    const auto& p=c.helical;
    if(!std::isfinite(p.pitch)||p.pitch<=1e-6)throw std::runtime_error("Stoupání musí být kladné");
    auto s=sketcher::Sketch::from_serialized(p.sketches[0]);
    const auto circle=std::ranges::find_if(s.circles,[&](auto& a){return a.id==p.circle_id&&!a.construction;});
    Path result;P center;
    if(circle!=s.circles.end()) {center=point(s,circle->center_point_id);result.radius=circle->radius;}
    else {
        // A stored circle reference remains authoritative. Its loss must not
        // silently rebind to unrelated geometry during regeneration.
        if(!p.circle_id.empty())throw std::runtime_error("Chybí základní kružnice. Opravte základní skicu.");
        result.contour.emplace(s);const auto c=result.contour->center();center={c.x,c.y};
        result.base_x=s.resolved_x_axis;result.base_y=s.resolved_y_axis;
    }
    const auto start=point(s,p.start_point_id);
    if(result.contour) {
        result.start_station=result.contour->station({start[0],start[1],0});result.radius=distance(center,start);
        if(result.radius<=1e-7)throw std::runtime_error("Počáteční bod základního obrysu nesmí ležet na ose.");
    }else if(circle->radius<=1e-7||std::abs(distance(center,start)-circle->radius)>1e-6)throw std::runtime_error("Počáteční bod musí ležet na kružnici");
    result.origin=s.world_point(center[0],center[1]);result.axis=unit(s.resolved_normal);
    result.radial=unit(sub(s.world_point(start[0],start[1]),result.origin));
    result.azimuth=unit(cross(result.axis,result.radial));result.pitch=p.pitch;result.left=p.left_handed;
    if(p.spiral) {
        if(result.contour)throw std::runtime_error("A flat spiral requires a base circle.");
        if(require_guide)flat_spiral(result,*p.spiral,c.id);
        return result;
    }
    if(!require_guide)return result;
    result.curves=guide_curves(sketcher::Sketch::from_serialized(p.sketches[1]),p.guide_start_point_id);
    const double dy=result.curves.back().end[1];
    if(std::abs(dy)<1e-7||std::abs(dy)/p.pitch>1000)throw std::runtime_error("Neplatná výška nebo více než 1000 otáček");
    for(std::size_t i=0;i<result.curves.size();++i){
        const auto& curve=result.curves[i]; P previous=curve.at(0);
        for(int j=1;j<=2048;++j){auto q=curve.at(double(j)/2048);
            if(!std::isfinite(q[0])||!std::isfinite(q[1])||result.radius+q[0]<=1e-6||(q[1]-previous[1])*dy<=0)
                throw std::runtime_error("Vodicí dráha musí postupovat ve výšce jedním směrem a zůstat mimo osu");
            previous=q;
        }
        if(i&&dot(unit(result.derivative(i-1,1)),unit(result.derivative(i,0)))<1-1e-7)
            throw std::runtime_error("Segmenty vodicí dráhy musí navazovat tečně");
        for(double u:{0.,1.})if(std::abs(dot(unit(result.derivative(i,u)),result.axis))<1e-9)
            throw std::runtime_error("Vodicí dráha nesmí mít čistě radiální tečnu");
    }
    return result;
}
} // namespace zima::document::helical_geometry
