// Exact-surface quadrature for certified rectangular parameter domains.
// This helper changes neither a face nor its persistent/reference topology.
#include <math.hxx>
#include <math_Vector.hxx>
#include <array>
#include <limits>
#include <optional>

namespace rectangular_surface_integrals {
using Moments=std::array<double,10>;
struct Integral {Moments value{},magnitude{};};
struct Rule {
    math_Vector points,weights;
    explicit Rule(int count):points(1,count),weights(1,count) {
        math::GaussPoints(count,points);math::GaussWeights(count,weights);
    }
};
inline void add(double value,double& sum,double& correction) {
    const double corrected=value-correction,next=sum+corrected;
    correction=(next-sum)-corrected;sum=next;
}
inline std::optional<GProp_GProps> calculate(const TopoDS_Face& face,const gp_Pnt& origin) {
    BRepAdaptor_Surface surface(face);
    const double orientation=face.Orientation()==TopAbs_REVERSED?-1.:1.;
    static const Rule coarse(16),fine(32);
    std::size_t evaluations=0;
    const auto integrate=[&](double u0,double u1,double v0,double v1,const Rule& rule) {
        Integral result;Moments correction{};
        const double hu=(u1-u0)*.5,hv=(v1-v0)*.5,um=(u0+u1)*.5,vm=(v0+v1)*.5;
        for(int v=1;v<=rule.points.Length();++v)for(int u=1;u<=rule.points.Length();++u) {
            gp_Pnt point;gp_Vec du,dv;surface.D1(um+hu*rule.points(u),vm+hv*rule.points(v),point,du,dv);
            ++evaluations;
            const gp_Vec r(origin,point);
            const double x=r.X(),y=r.Y(),z=r.Z();
            // div(r*m)/(degree(m)+3) = m for each homogeneous monomial.
            // Integrate volume, three first moments and six second moments
            // together from the exact authored surface and its derivatives.
            const double flux=orientation*r.Dot(du.Crossed(dv))*hu*hv*rule.weights(u)*rule.weights(v);
            const Moments sample{flux/3.,flux*x/4.,flux*y/4.,flux*z/4.,
                flux*x*x/5.,flux*y*y/5.,flux*z*z/5.,flux*x*y/5.,flux*x*z/5.,flux*y*z/5.};
            for(std::size_t k=0;k<sample.size();++k) {
                add(sample[k],result.value[k],correction[k]);result.magnitude[k]+=std::abs(sample[k]);
            }
        }
        return result;
    };
    const double u0=surface.FirstUParameter(),u1=surface.LastUParameter();
    const double v0=surface.FirstVParameter(),v1=surface.LastVParameter();
    const auto initial=integrate(u0,u1,v0,v1,fine);
    Moments budget;
    for(std::size_t k=0;k<budget.size();++k)budget[k]=1e-12*std::max(1.,std::abs(initial.value[k]));
    const auto refine=[&](auto&& self,double a,double b,double c,double d,
            const Integral& high,const Moments& tolerance,unsigned depth)->std::optional<Integral> {
        const auto low=integrate(a,b,c,d,coarse);
        bool converged=true;
        for(std::size_t k=0;k<tolerance.size();++k) {
            if(!std::isfinite(high.value[k])||!std::isfinite(low.value[k]))return {};
            const double rounding=64*std::numeric_limits<double>::epsilon()*high.magnitude[k];
            converged=converged&&std::abs(high.value[k]-low.value[k])<=tolerance[k]+rounding;
        }
        if(converged)return high;
        if(depth>=8||evaluations>200000)return {};
        const double m=(a+b)*.5,n=(c+d)*.5;
        const std::array<std::array<double,4>,4> children{{{a,m,c,n},{m,b,c,n},{a,m,n,d},{m,b,n,d}}};
        Moments child_budget=tolerance;for(auto& value:child_budget)value*=.25;
        Integral result;Moments correction{};
        for(const auto& child:children) {
            const auto part=self(self,child[0],child[1],child[2],child[3],
                integrate(child[0],child[1],child[2],child[3],fine),child_budget,depth+1);
            if(!part)return {};
            for(std::size_t k=0;k<tolerance.size();++k) {
                add(part->value[k],result.value[k],correction[k]);result.magnitude[k]+=part->magnitude[k];
            }
        }
        return result;
    };
    const auto result=refine(refine,u0,u1,v0,v1,initial,budget,0);
    if(!result)return {};
    const auto& m=result->value;
    if(std::abs(m[0])<=1e-30) {
        if(std::ranges::all_of(m,[](double value){return value==0.;}))return GProp_GProps(origin);
        return {};
    }
    struct Properties : GProp_GProps {
        Properties(const gp_Pnt& origin,const Moments& m):GProp_GProps(origin) {
            dim=m[0];g=gp_Pnt(m[1]/dim,m[2]/dim,m[3]/dim);
            inertia=gp_Mat(m[5]+m[6],-m[7],-m[8],-m[7],m[4]+m[6],-m[9],-m[8],-m[9],m[4]+m[5]);
        }
    };
    return Properties(origin,m);
}
} // namespace rectangular_surface_integrals
