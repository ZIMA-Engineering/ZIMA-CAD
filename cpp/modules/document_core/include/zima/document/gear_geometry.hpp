#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/kernel/gearing_math.hpp>

// Analytic transverse gear geometry. No OCCT, viewer or document mutation.
// Lengths are millimetres, internal angles radians. Cutter corners are circular
// in the normal rack section and elliptical in a helical transverse section.
namespace zima::document::gear_geometry {
using kernel::gearing::pi;
using kernel::gearing::Point;
using kernel::gearing::norm;
using kernel::gearing::cross;
using kernel::gearing::rotate;
using kernel::gearing::involute;
using kernel::gearing::require;
using kernel::gearing::Cubic;
using kernel::gearing::evaluate;
namespace detail=kernel::gearing::detail;

class Profile {
public:
    Parameters parameters;
    double alpha{},beta{},cos_beta{},r{},rb{},ra{},rf{},shift_mm{},rho{},vc{},uc{},vt{},phase{};
    double root_end{},flank_start{},flank_end{},error_budget{},max_bound{};
    bool undercut{};
    std::vector<Cubic> root,flank;

    explicit Profile(Parameters p,double refinement=1):parameters(p) {
        for(double v:{p.module,p.pressure_degrees,p.shift,p.helix_degrees,p.cutter_depth,p.cutter_radius,p.tip_shortening,p.thickness_reduction,refinement})
            require(std::isfinite(v),"Gear parameters must be finite");
        require(p.module>1e-6&&p.teeth>=2&&p.teeth<=1000&&p.pressure_degrees>0&&p.pressure_degrees<90&&std::abs(p.helix_degrees)<90&&
            p.cutter_depth>0&&p.cutter_radius>=0&&p.tip_shortening>=0&&p.thickness_reduction>=0&&refinement>0&&refinement<=1,
            "Invalid gear or generating rack parameters");
        beta=p.helix_degrees*pi/180;cos_beta=std::cos(beta);
        const double alpha_n=p.pressure_degrees*pi/180;
        alpha=std::atan(std::tan(alpha_n)/cos_beta);
        r=p.module*p.teeth/(2*cos_beta);rb=r*std::cos(alpha);
        shift_mm=p.shift*p.module;rho=p.cutter_radius*p.module;
        ra=r+p.module*(1+p.shift-p.tip_shortening);rf=r+shift_mm-p.cutter_depth*p.module;
        vc=-p.cutter_depth*p.module+rho;vt=vc-rho*std::sin(alpha_n);
        uc=(pi*p.module/4+vt*std::tan(alpha_n)-rho*std::cos(alpha_n)+p.thickness_reduction/2)/cos_beta;
        phase=pi/(2*p.teeth)-2*p.shift*std::tan(alpha_n)/p.teeth+p.thickness_reduction/(2*cos_beta*r)-involute(alpha);
        error_budget=std::min(.001,.0005*p.module)*.25*refinement;
        require(uc>=0&&rf>1e-6&&ra>rb&&ra>rf,"Generating rack or gear radii do not define a usable tooth");
        flank_end=std::sqrt((ra-rb)*(ra+rb))/rb;
        require(2*pi*ra/p.teeth-2*ra*(phase+involute(std::atan(flank_end)))>1e-7*p.module,"Gear tooth tip is pointed or overlapping");
        root_end=-alpha_n;
        double q=r*std::sin(alpha)+(shift_mm+vt)/std::sin(alpha);
        undercut=q<0;
        if(!undercut)flank_start=q/rb;
        else trim_undercut();
        require(flank_start<flank_end,"Undercut removes the complete usable involute");
        require(norm(root_point(root_end)-flank_point(flank_start))<1e-8*p.module,"Generated root does not meet the retained involute");
        fit(true,-pi/2,root_end,root,0);
        fit(false,flank_start,flank_end,flank,0);
    }

    template<class T> std::pair<detail::Jet<T>,detail::Jet<T>> curve(bool is_root,detail::Jet<T> t)const {
        using J=detail::Jet<T>;
        auto [s,c]=detail::sincos(t);
        if(is_root){
            const J u=J(uc)+J(rho/cos_beta)*c,v=J(vc)+J(rho)*s;
            const J phi=(u-J(cos_beta)*(c/s)*(J(shift_mm)+v))/J(r);
            auto [sp,cp]=detail::sincos(phi);
            const J x=u-J(r)*phi,y=J(r+shift_mm)+v;
            return {cp*x+sp*y,cp*y-sp*x};
        }
        const J x=J(rb)*(c+t*s),y=J(rb)*(s-t*c);
        return {J(std::sin(phase))*x+J(std::cos(phase))*y,J(std::cos(phase))*x-J(std::sin(phase))*y};
    }
    Point point(bool root_curve,double t)const {auto [x,y]=curve(root_curve,detail::Jet<double>::variable(t));return {x.c[0],y.c[0]};}
    Point tangent(bool root_curve,double t)const {auto [x,y]=curve(root_curve,detail::Jet<double>::variable(t));return {x.c[1],y.c[1]};}
    Point root_point(double t)const{return point(true,t);}
    Point flank_point(double t)const{return point(false,t);}

    // Independent inverse-motion cutter membership, used by verification.
    bool inside_cutter(Point gear_point,double roll,double margin=0)const {
        Point p=rotate(gear_point,roll);double v=p.y-r-shift_mm;
        if(v < -parameters.cutter_depth*parameters.module+margin)return false;
        double half;
        if(v<vt){
            const double rr=rho*rho-(v-vc)*(v-vc);
            if(rr<0)return false;
            half=uc+std::sqrt(rr)/cos_beta;
        }else half=(pi*parameters.module/4+v*std::tan(parameters.pressure_degrees*pi/180)+parameters.thickness_reduction/2)/cos_beta;
        const double u=std::remainder(p.x+r*roll,pi*parameters.module/cos_beta);
        return half-std::abs(u)>margin;
    }

private:
    double positive_roll(Point p)const {return std::sqrt(std::max(0.,(norm(p)-rb)*(norm(p)+rb)))/rb;}
    void trim_undercut(){
        // Isolate intersections rather than joining the negative involute branch.
        // Candidate intervals are checked in increasing root parameter order.
        const auto residual=[&](double theta){Point p=root_point(theta);return cross(p,flank_point(positive_roll(p)));};
        double previous=-pi/2;bool found=false;
        for(int i=1;i<=2048&&!found;++i){
            double next=-pi/2+(root_end+pi/2)*i/2048;
            double a=previous,b=next;previous=next;
            if(norm(root_point(b))<rb)continue;
            if(norm(root_point(a))<rb){
                for(int j=0;j<70;++j){double mid=(a+b)/2;if(norm(root_point(mid))<rb)a=mid;else b=mid;}a=b;b=next;
            }
            if(residual(a)<0||residual(b)>0)continue;
            for(int j=0;j<80;++j){double mid=(a+b)/2;if(residual(mid)>0)a=mid;else b=mid;}
            root_end=(a+b)/2;flank_start=positive_roll(root_point(root_end));found=true;
        }
        require(found,"Cannot resolve the generated undercut boundary");
    }
    void fit(bool is_root,double a,double b,std::vector<Cubic>& output,int depth){
        require(depth<30,"Gear curve precision could not be reached");
        auto [x,y]=curve(is_root,detail::Jet<detail::Interval>::variable({a,b}));
        double derivative_bound=24*std::hypot(detail::magnitude(x.c[4]),detail::magnitude(y.c[4]));
        double dt=b-a,bound=detail::up(derivative_bound*std::pow(dt,4)/384);
        require(std::isfinite(bound),"Gear curve derivative bound is not finite");
        if(bound>error_budget){double mid=(a+b)/2;fit(is_root,a,mid,output,depth+1);fit(is_root,mid,b,output,depth+1);return;}
        Point first=point(is_root,a),last=point(is_root,b);
        output.push_back({a,b,bound,{first,first+tangent(is_root,a)*(dt/3),last-tangent(is_root,b)*(dt/3),last}});
        max_bound=std::max(max_bound,bound);
    }
};
}
