#include <zima/flow/sketch_airfoil.hpp>
#include <zima/document/member_profile.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <stdexcept>

namespace zima::flow {

sketcher::CurveEquation naca0012() {
    // Closed trailing edge. Squaring t removes the square-root singularity
    // at the nose and gives two polynomial spans for the native fitter.
    return {"chord*t*t",
        "5*chord*thickness*t*(0.2969+abs(t)*(-0.1260+t*t*(-0.3516+t*t*(0.2843-0.1036*t*t))))",
        "-1","1","chord = 1000\nthickness = 0.12"};
}

namespace {
using E=kernel::ExtrusionRequest;
struct Point { double x,y; };
using Curve=std::function<Point(double)>;
struct Span { std::size_t curve; double a,b; Point p,q; };
constexpr double turn=2*std::numbers::pi;
void check(bool valid) {
    if(!valid)throw std::invalid_argument("Expected one closed airfoil with its chord along positive sketch X");
}

// Bracket intersections separately on each native knot span. Only the
// parameter brackets are sampled. Panel vertices come from the curve itself.
struct Boundary {
    std::vector<Curve> curves;
    std::vector<Span> spans;
    void append(Curve fn,const std::vector<double>& knots,int steps) {
        const auto id=curves.size();
        auto& curve=curves.emplace_back(std::move(fn));
        std::vector<double> t{0.};
        for(std::size_t k=1;k<knots.size();++k)if(knots[k]>knots[k-1]) {
            check(t.size()+steps<=65536);
            for(int i=1;i<=steps;++i)t.push_back(std::lerp(knots[k-1],knots[k],double(i)/steps));
        }
        check(t.size()>=2&&spans.size()+t.size()<=65536);
        auto p=curve(0.);
        for(std::size_t i=1;i<t.size();++i) {
            double b=t[i];
            auto q=curve(b);
            // The nose need not lie on a knot or a sampling station.
            if(i+1<t.size()) {
                const auto r=curve(t[i+1]);
                if((q.x-p.x)*(r.x-q.x)<=0. && p.x!=q.x) {
                    const bool minimum=p.x>q.x;
                    double lo=t[i-1],hi=t[i+1];
                    for(int j=0;j<68;++j) {
                        const double l=std::lerp(lo,hi,1./3),h=std::lerp(lo,hi,2./3);
                        if((curve(l).x<curve(h).x)==minimum)hi=h;else lo=l;
                    }
                    const auto mid=(lo+hi)*.5;
                    const auto candidate=curve(mid);
                    if(minimum?candidate.x<q.x:candidate.x>q.x) {
                        t[i]=b=mid;q=candidate;
                    }
                }
            }
            spans.push_back({id,t[i-1],b,p,q});
            p=q;
        }
    }

    void spline(kernel::BSplineGeometry g) {
        g.validate();
        std::vector<double> knots;
        const double start=g.knots[g.degree],length=g.knots[g.poles.size()]-start;
        for(auto i=std::size_t(g.degree);i<=g.poles.size();++i)
            knots.push_back((g.knots[i]-start)/length);
        append([g=std::move(g)](double t){
            auto p=kernel::bspline_value(g,t);return Point{p.x,p.y};
        },knots,32);
    }
    void line(Point a,Point b) {
        append([=](double t){return Point{std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};},{0.,1.},1);
    }
    double ordinate(const Span& s,double x) const {
        double a=s.a,b=s.b;
        const auto& eval=curves[s.curve];
        for(int i=0;i<46;++i) {
            const double mid=(a+b)*.5;
            if((eval(mid).x<x)==(s.p.x<s.q.x))a=mid;else b=mid;
        }
        return eval((a+b)*.5).y;
    }
};

Airfoil finish(const Boundary& boundary,double mm_per_unit,int count) {
    check(count>=16&&count<=320&&mm_per_unit>0&&std::isfinite(mm_per_unit));
    const auto& edges=boundary.spans;
    check(!edges.empty());
    const auto extrema=std::ranges::minmax_element(edges,{},[](const Span& s){return s.p.x;});
    const auto nose=extrema.min->p,tail=extrema.max->p;
    const double chord=tail.x-nose.x;
    check(chord>1.e-9&&std::abs(tail.y-nose.y)<1.e-6*chord);
    int turns=0;
    for(std::size_t i=0;i<edges.size();++i) {
        const auto& s=edges[i];
        const auto& next=edges[(i+1)%edges.size()];
        check(std::hypot(s.q.x-next.p.x,s.q.y-next.p.y)<1.e-8*chord);
        check(s.q.x!=s.p.x);
        if((s.q.x>s.p.x)!=(next.q.x>next.p.x))++turns;
    }
    check(turns==2);
    Airfoil foil{chord*mm_per_unit*.001,{}, {nose.x*mm_per_unit,nose.y*mm_per_unit}};
    foil.stations.push_back({0,0,0});
    bool rising_upper=false;
    for(int i=1;i<count;++i) {
        const double f=.5*(1.-std::cos(std::numbers::pi*i/count)),x=nose.x+f*chord;
        double y[2]{};
        int hits=0;
        for(const auto& s:edges) {
            if((s.p.x<=x)==(s.q.x<=x))continue;
            check(hits<2);
            ++hits;
            y[s.p.x<s.q.x?0:1]=(boundary.ordinate(s,x)-nose.y)/chord;
        }
        check(hits==2);
        // Keep the side identity fixed, including for reversed loop order.
        if(i==1)rising_upper=y[0]>y[1];
        if(!rising_upper)std::swap(y[0],y[1]);
        check(y[0]>y[1]);
        foil.stations.push_back({f,y[0],y[1]});
    }
    foil.stations.push_back({1,0,0});
    return foil;
}
} // namespace

Airfoil sketch_airfoil(const sketcher::Sketch& sk,double mm_per_unit,int count) {
    check(!sk.suppressed&&!std::ranges::any_of(sk.external_references,[](const auto& r){return r.broken;}));
    const auto request=document::section_boundaries(sk);
    check(request.additional_profile_regions.empty()&&request.inner_profiles.empty()&&!request.wall);
    Boundary boundary;
    const auto point=[&](kernel::Vec3 p) {
        const auto xy=sk.local_point(p);
        return Point{xy[0],xy[1]};
    };
    if(const auto* polygon=std::get_if<E::PolygonProfile>(&request.outer_profile)) {
        const auto& v=polygon->vertices;
        for(std::size_t i=0;i<v.size();++i)boundary.line(point(v[i]),point(v[(i+1)%v.size()]));
    } else if(const auto* loop=std::get_if<E::CurvedProfile>(&request.outer_profile)) {
        for(const auto& item:loop->curves)std::visit([&](const auto& c) {
            using C=std::decay_t<decltype(c)>;
            const auto a=point(c.start),b=point(c.end);
            if constexpr(std::is_same_v<C,E::LineCurve>)boundary.line(a,b);
            else if constexpr(std::is_same_v<C,E::BSplineCurve>) {
                check(!c.interpolating&&!c.periodic);
                kernel::BSplineGeometry g{c.degree,c.control_points,c.knots,c.weights};
                for(auto& pole:g.poles) {
                    auto p=point(pole);pole={p.x,p.y,0.};
                }
                boundary.spline(std::move(g));
            } else if constexpr(std::is_same_v<C,E::ArcCurve>) {
                const auto m=point(c.middle);
                const double u=m.x-a.x,v=m.y-a.y,x=b.x-a.x,y=b.y-a.y;
                const double det=2*(u*y-v*x);
                check(std::abs(det)>1.e-16);
                const Point center{a.x+((u*u+v*v)*y-(x*x+y*y)*v)/det,
                                   a.y+((x*x+y*y)*u-(u*u+v*v)*x)/det};
                const auto angle=[&](Point p){return std::atan2(p.y-center.y,p.x-center.x);};
                const double start=angle(a),r=std::hypot(a.x-center.x,a.y-center.y);
                double sweep=std::fmod(angle(b)-start+turn,turn);
                if(std::fmod(angle(m)-start+turn,turn)>sweep)sweep-=turn;
                boundary.append([=](double t){
                    return Point{center.x+r*std::cos(start+sweep*t),center.y+r*std::sin(start+sweep*t)};
                },{0.,1.},96);
            } else check(false);
        },item);
    }
    return finish(boundary,mm_per_unit,count);
}

Airfoil section_airfoil(std::vector<kernel::BSplineGeometry> curves,double mm_per_unit,int count) {
    Boundary boundary;
    for(auto& c:curves)boundary.spline(std::move(c));
    return finish(boundary,mm_per_unit,count);
}
} // namespace zima::flow
