#pragma once

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Face.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Standard_Failure.hxx>
#include <math.hxx>
#include <math_Vector.hxx>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <vector>

namespace zima::kernel::detail {

struct PeriodicStepVolume {
    double volume;
    double absolute_error;
};

// A trimmed periodic surface can extend past the last basis knot. Integrating
// over just the original knot vector leaves a seam or a repeated knot inside
// a quadrature interval. Use the actual pcurves in the face's unwrapped UV
// chart. No change to the face, its tolerances or its topology is needed.
inline std::optional<PeriodicStepVolume> periodic_step_volume(
        const TopoDS_Face& face,const gp_Pnt& origin,double tolerance) {
    try {
        BRepAdaptor_Surface surface(face);
        if(surface.GetType()!=GeomAbs_BSplineSurface||!surface.IsUPeriodic()||
                surface.IsVPeriodic()||face.NbChildren()==0)return {};
        const auto spline=surface.BSpline();
        BRepGProp_Face domain(face,true);
        double u0,u1,v0,v1;
        domain.Bounds(u0,u1,v0,v1);
        const auto period=surface.UPeriod();
        const auto first=spline->UKnot(1);
        if(!(period>0&&u0<u1&&v0<v1))return {};
        const double shift=period*std::floor((u0-first)/period);
        // Bounds from the trims can be slightly wider than a period. Check
        // coverage by the two actual knot ranges without clamping the trims.
        const double seam=first+shift+period;
        if(!(u0<seam&&seam<u1&&u1<=seam+period))return {};
        std::vector<double> us,vs;
        for(int repeat=0;repeat<2;++repeat)
            for(int i=1;i<spline->NbUKnots();++i)
                us.push_back(spline->UKnot(i)+shift+repeat*period);
        for(int i=1;i<=spline->NbVKnots();++i)vs.push_back(spline->VKnot(i));

        struct Rule {
            math_Vector nodes,weights;
            explicit Rule(int n):nodes(1,n),weights(1,n) {
                math::GaussPoints(n,nodes);
                math::GaussWeights(n,weights);
            }
        };
        static const Rule coarse(24),fine(32),cross(16);
        // F = (S - origin) . (Su x Sv) / 3, with the original face sense.
        // Green's theorem gives either integral of (integral F du) dv or
        // minus integral of (integral F dv) du on the same oriented trims.
        // Require independent agreement in both directions as well as order
        // refinement. Unsupported or unconverged inputs keep the OCCT path.
        double low=0.,high=0.,other=0.;
        constexpr std::size_t max_samples=16'000'000;
        std::size_t work=0;
        for(BRepGProp_Domain trim(face);trim.More();trim.Next()) {
            if(!domain.Load(trim.Value()))return {};
            const double start=domain.FirstParameter(),end=domain.LastParameter();
            if(!(start<end))return {};
            const auto knots=domain.GetTKnots(start,end);
            std::vector<double> cuts{start,end};
            for(int i=knots->Lower()+1;i<=knots->Upper();++i) {
                const double a=knots->Value(i-1),b=knots->Value(i);
                if(!(a<b))continue;
                cuts.push_back(a);
                // Split bracketed intersections with either surface knot
                // family, including the translated copy past the seam.
                const auto p=domain.Value2d(a),q=domain.Value2d(b);
                for(int axis:{1,2}) {
                    const double x=p.Coord(axis),y=q.Coord(axis);
                    const auto& grid=axis==1?us:vs;
                    for(auto it=std::upper_bound(grid.begin(),grid.end(),std::min(x,y));
                            it!=grid.end()&&*it<std::max(x,y);++it) {
                        double l=a,r=b;
                        for(int j=0;j<56;++j) {
                            const double mid=std::midpoint(l,r);
                            if(mid==l||mid==r)break;
                            if((domain.Value2d(mid).Coord(axis)<*it)==(x<y))l=mid;
                            else r=mid;
                        }
                        cuts.push_back(std::midpoint(l,r));
                    }
                }
            }
            std::sort(cuts.begin(),cuts.end());
            cuts.erase(std::unique(cuts.begin(),cuts.end()),cuts.end());
            const auto integrate=[&](const Rule& rule,bool reverse,double& sum) {
                const auto& grid=reverse?vs:us;
                for(std::size_t i=1;i<cuts.size();++i) {
                    const double tm=std::midpoint(cuts[i-1],cuts[i]);
                    const double th=(cuts[i]-cuts[i-1])*.5;
                    for(int j=1;j<=rule.nodes.Length();++j) {
                        gp_Pnt2d p;gp_Vec2d d;
                        domain.D12d(tm+th*rule.nodes(j),p,d);
                        const double weight=reverse?-d.X():d.Y();
                        if(weight==0.)continue;
                        const double upper=reverse?p.Y():p.X(),fixed=reverse?p.X():p.Y();
                        double lower=reverse?v0:u0;
                        auto next=std::upper_bound(grid.begin(),grid.end(),lower);
                        double inner=0.;
                        do {
                            double to=upper;
                            if(next!=grid.end()&&*next<upper) {
                                to=*next;
                                ++next;
                            }
                            const double mid=std::midpoint(lower,to),half=(to-lower)*.5;
                            if((work+=rule.nodes.Length())>max_samples)return false;
                            double span=0.;
                            for(int k=1;k<=rule.nodes.Length();++k) {
                                const double x=mid+half*rule.nodes(k);
                                gp_Pnt point;gp_Vec normal;
                                domain.Normal(reverse?fixed:x,reverse?x:fixed,point,normal);
                                span+=rule.weights(k)*gp_Vec(origin,point).Dot(normal);
                            }
                            inner+=half*span;
                            lower=to;
                        } while(lower<upper);
                        sum+=inner*weight*th*rule.weights(j)/3.;
                    }
                }
                return std::isfinite(sum);
            };
            if(!integrate(coarse,false,low)||!integrate(fine,false,high)||
                    !integrate(cross,true,other))return {};
        }
        const double error=std::max(std::abs(low-high),std::abs(other-high));
        if(!work||high==0.||error>tolerance*std::abs(high))return {};
        return PeriodicStepVolume{high,error};
    } catch(const Standard_Failure&) {
        return {};
    }
}
} // namespace zima::kernel::detail
