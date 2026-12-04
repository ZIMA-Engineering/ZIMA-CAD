#pragma once
#include <zima/kernel/gearing_math.hpp>
#include <zima/kernel/gearing_surface.hpp>
#include <zima/kernel/worm_gear_parameters.hpp>

// Analytic ZA worm/cutter envelope in a right-angle worm-wheel drive. The
// authored axial section, not samples or an unconstrained Loft, defines it.
// See doc/WORM_GEAR_RESEARCH.md for axes and independent contact equations.
namespace zima::kernel::gearing::worm_detail {
using detail::Jet;using detail::Interval;using detail::down;using detail::up;
inline double sqrt(double x){return std::sqrt(x);}
inline double asin(double x){return std::asin(x);}
inline Interval sqrt(Interval x){
    require(x.lo>0,"Gear curve interval crosses a singularity");
    return {down(std::sqrt(x.lo)),up(std::sqrt(x.hi))};
}
inline Interval asin(Interval x){
    require(x.lo>-1&&x.hi<1,"Gear curve interval crosses a singularity");
    constexpr double guard=8*std::numeric_limits<double>::epsilon();
    return {down(std::asin(x.lo)-guard),up(std::asin(x.hi)+guard)};
}
template<class T> Jet<T> sqrt(const Jet<T>& x){
    Jet<T> r;r.c[0]=worm_detail::sqrt(x.c[0]);
    for(unsigned n=1;n<5;++n){T a=x.c[n];for(unsigned k=1;k<n;++k)a=a-r.c[k]*r.c[n-k];r.c[n]=a/(T(2)*r.c[0]);}
    return r;
}
template<class T> Jet<T> asin(const Jet<T>& x){
    Jet<T> d;for(unsigned i=0;i<4;++i)d.c[i]=T(i+1)*x.c[i+1];
    d=d/worm_detail::sqrt(Jet<T>(1)-x*x);
    Jet<T> r;r.c[0]=worm_detail::asin(x.c[0]);for(unsigned i=1;i<5;++i)r.c[i]=d.c[i-1]/T(i);
    return r;
}
}
namespace zima::kernel::gearing {
struct WormProfile {
    WormParameters parameters;
    double r,rho,rf,ra,rc,zc,alpha,p,join,tolerance,max_bound{};
    std::vector<Cubic> root,flank;
    explicit WormProfile(WormParameters input):parameters(input){
        r=input.module*input.diameter_quotient/2;rho=input.module*input.cutter_radius;
        rf=r-input.module*input.cutter_depth;ra=r+input.module;
        rc=rf+rho;alpha=input.pressure_degrees*pi/180;p=input.module*input.starts/2;
        zc=pi*input.module/4+input.thickness_reduction/2+(rc-r)*std::tan(alpha)-rho/std::cos(alpha);
        join=rc-rho*std::sin(alpha)-r;tolerance=std::min(1e-5,1e-5*input.module);
        require(std::isfinite(zc)&&std::isfinite(p)&&std::isfinite(ra)&&input.module>1e-6&&
            input.starts>0&&input.starts<=100&&(input.hand==1||input.hand==-1)&&
            alpha>0&&alpha<pi/2&&rf>0&&ra>rf&&rho>=0&&zc>0&&input.thickness_reduction>=0&&
            (pi*input.module/4+input.thickness_reduction/2+input.module*std::tan(alpha))/p<pi/input.starts,
            "Invalid worm or generating cutter parameters");
        if(rho>0)fit(true,pi/2,alpha,root,0);
        fit(false,join,input.module,flank,0);
    }
    template<class S> std::array<S,2> curve(bool corner,S u)const{
        using detail::sin;using detail::cos;
        const S radial=corner?S(rc)-S(rho)*sin(u):S(r)+u;
        const S axial=corner?S(zc)+S(rho)*cos(u):S(pi*parameters.module/4+parameters.thickness_reduction/2)+u*S(std::tan(alpha));
        return {radial*sin(axial/S(p)),radial*cos(axial/S(p))};
    }
    Point point(bool corner,double u)const{const auto q=curve(corner,u);return {q[0],q[1]};}
    Point tangent(bool corner,double u)const{const auto q=curve(corner,detail::Jet<double>::variable(u));return {q[0].c[1],q[1].c[1]};}
    void fit(bool corner,double a,double b,std::vector<Cubic>& output,unsigned depth){
        require(depth<30,"Gear curve precision could not be reached");
        const auto q=curve(corner,detail::Jet<detail::Interval>::variable({std::min(a,b),std::max(a,b)}));
        const double bound=detail::up(std::hypot(detail::magnitude(q[0].c[4]),detail::magnitude(q[1].c[4]))*std::pow(b-a,4)/16);
        if(bound>tolerance){const auto mid=(a+b)/2;fit(corner,a,mid,output,depth+1);fit(corner,mid,b,output,depth+1);return;}
        const auto first=point(corner,a),last=point(corner,b);const auto dt=(b-a)/3;
        output.push_back({a,b,bound,{first,first+tangent(corner,a)*dt,last-tangent(corner,b)*dt,last}});max_bound=std::max(max_bound,bound);
    }
};
struct WormWheelEnvelope {
    WormParameters parameters;
    double m,p,r1,r2,E,alpha,rho,ra,rc,zc,join;
    explicit WormWheelEnvelope(WormParameters input):parameters(input){
        m=input.module;r1=m*input.diameter_quotient/2;r2=m*input.wheel_teeth/2;
        p=input.hand*m*input.starts/2;E=r1+r2;alpha=input.pressure_degrees*pi/180;
        rho=m*input.cutter_radius;ra=r1+m*input.cutter_depth;rc=ra-rho;
        zc=pi*m/4+input.thickness_reduction/2-(rc-r1)*std::tan(alpha)-rho/std::cos(alpha);
        join=rc+rho*std::sin(alpha)-r1;
        require(std::isfinite(E)&&std::isfinite(zc)&&std::isfinite(p)&&m>1e-6&&
            input.starts>0&&input.starts<=100&&input.wheel_teeth>=2&&input.wheel_teeth<=1000&&
            (input.hand==1||input.hand==-1)&&r1>m&&alpha>0&&alpha<pi/2&&
            input.cutter_depth>0&&rho>=0&&zc>0&&input.thickness_reduction>=0,
            "Invalid worm or generating cutter parameters");
    }
    // Branch 0: cylindrical tip floor; 1: circular tip corner; 2: axial flank.
    // r,z,dr/du,dz/du refer to the worm's generating axial section.
    template<class S> std::array<S,4> profile(unsigned branch,S u,int side)const{
        using detail::sin;using detail::cos;
        if(branch==0)return {S(ra),S(side)*u,S(0),S(side)};
        if(branch==1)return {S(rc)+S(rho)*sin(u),S(side)*(S(zc)+S(rho)*cos(u)),
            cos(u),-S(side)*sin(u)}; // A zero-radius corner retains its normal fan.
        return {S(r1)+u,S(side)*(S(pi*m/4+parameters.thickness_reduction/2)-u*S(std::tan(alpha))),S(1),S(-side*std::tan(alpha))};
    }
    template<class S> std::array<S,3> point(unsigned branch,S u,S w,int side)const{
        using detail::sin;using detail::cos;using worm_detail::sqrt;using worm_detail::asin;
        const auto q=profile(branch,u,side);const auto s=w/q[0],c=-sqrt(S(1)-s*s);
        const auto theta=S(pi)-asin(s),x=q[0]*c;
        const auto nx=S(p)*q[2]*s-q[0]*q[3]*c,nz=q[0]*q[2];
        const auto t=(S(r1)+x)*nz/nx;
        const auto angle=-(q[1]+S(p)*theta-t)/S(r2);
        return {(S(E)+x)*cos(angle)+t*sin(angle),(S(E)+x)*sin(angle)-t*cos(angle),w};
    }
};

using WormSurfaceBounds=SurfaceBounds;
using WormSurfacePatch=SurfacePatch;
struct WormSurfaceGrid {
    WormWheelEnvelope envelope;
    std::array<std::vector<double>,3> u{{{0,1},{0,1},{0,1}}};
    std::vector<double> v;
    double tolerance,max_bound{};
    explicit WormSurfaceGrid(WormParameters p,double low,double high,double budget):envelope(p),v{low,high},tolerance(budget){
        require(std::isfinite(low)&&std::isfinite(high)&&std::isfinite(budget)&&high>low&&budget>0,
            "Invalid worm surface interval");
        require(std::max(std::abs(low),std::abs(high))<envelope.r1-1.1*envelope.m,
            "Worm wheel width crosses the generating surface singularity");
        for(unsigned iteration=0;;++iteration){
            require(iteration<30,"Worm surface precision could not be reached");
            std::array<std::vector<double>,3> split_u;std::vector<double> split_v;
            max_bound=0;
            for(unsigned branch=0;branch<3;++branch)for(std::size_t i=1;i<u[branch].size();++i)
            for(std::size_t j=1;j<v.size();++j)for(int side:{-1,1}){
                const auto a=u[branch][i-1],b=u[branch][i],c=v[j-1],d=v[j];
                WormSurfaceBounds e;
                try{e=bounds(branch,a,b,c,d,side);}catch(const std::invalid_argument&){e={INFINITY,INFINITY,INFINITY};}
                if(e.total>tolerance){
                    if(e.u>=e.v)split_u[branch].push_back((a+b)/2);
                    if(e.v>=e.u)split_v.push_back((c+d)/2);
                }else max_bound=std::max(max_bound,e.total);
            }
            if(split_v.empty()&&std::ranges::all_of(split_u,[](const auto& a){return a.empty();}))break;
            const auto merge=[](auto& target,const auto& added){target.insert(target.end(),added.begin(),added.end());std::ranges::sort(target);target.erase(std::unique(target.begin(),target.end()),target.end());};
            merge(v,split_v);for(unsigned i=0;i<3;++i)merge(u[i],split_u[i]);
            std::size_t cells=0;for(const auto& branch:u)cells+=(branch.size()-1)*(v.size()-1);
            require(cells<=100000,"Worm surface subdivision exceeds capacity");
        }
    }
    template<class S> std::array<S,3> point(unsigned branch,S t,S w,int side)const{
        const double a=branch==0?0:branch==1?pi/2:envelope.join;
        const double b=branch==0?envelope.zc:branch==1?envelope.alpha:-1.1*envelope.m;
        return envelope.point(branch,S(a)+S(b-a)*t,w,side);
    }
    WormSurfaceBounds bounds(unsigned branch,double a,double b,double c,double d,int side)const{
        return surface_bounds([&](auto x,auto y){return point(branch,x,y,side);},a,b,c,d);
    }
    WormSurfacePatch patch(unsigned branch,double a,double b,double c,double d,int side)const{
        return surface_patch([&](auto x,auto y){return point(branch,x,y,side);},a,b,c,d);
    }
};
}
