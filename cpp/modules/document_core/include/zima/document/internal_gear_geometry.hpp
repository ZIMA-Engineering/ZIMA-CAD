#pragma once
#include <zima/document/gear_geometry.hpp>

// Transverse pinion-cutter envelope for an internal gear. The generating cutter,
// rather than a mirrored external rack root, defines the root geometry. The
// helical variant specifies normal module, pressure angle and profile shifts;
// its cutter corner is explicitly circular in the transverse section.
namespace zima::document::gear_geometry {
struct InternalParameters {
    Parameters gear;
    unsigned cutter_teeth{30};
    double cutter_shift{};
    double rim_thickness{6};
};
namespace internal_detail {
inline double sqrt(double v){return std::sqrt(v);}
inline detail::Interval sqrt(detail::Interval v){
    require(v.lo>0,"Internal cutter velocity interval contains a singularity");
    return {detail::down(std::sqrt(v.lo)),detail::up(std::sqrt(v.hi))};
}
template<class T> detail::Jet<T> sqrt(const detail::Jet<T>& value){
    detail::Jet<T> result;result.c[0]=sqrt(value.c[0]);
    for(int n=1;n<5;++n){
        T coefficient=value.c[n];
        for(int k=1;k<n;++k)coefficient=coefficient-result.c[k]*result.c[n-k];
        result.c[n]=coefficient/(T(2)*result.c[0]);
    }
    return result;
}
inline double inverse_involute(double value){
    require(value>=0&&std::isfinite(value),"Internal gear working involute is negative");
    double a=0,b=pi/2-1e-10;
    for(unsigned i=0;i<80;++i){const double mid=(a+b)/2;if(involute(mid)<value)a=mid;else b=mid;}
    return (a+b)/2;
}
}

class InternalProfile {
public:
    InternalParameters parameters;
    double alpha{},working_alpha{},ratio{},center_distance{},r{},rb{},ra{},rf{},outer_radius{};
    double cutter_r{},cutter_rb{},cutter_ra{},rho{},cutter_base_angle{};
    Point corner_center;
    double root_first{},root_last{},flank_first{},flank_last{},error_budget{},max_bound{};
    std::vector<Cubic> root,flank;

    explicit InternalProfile(InternalParameters input,double refinement=1):parameters(input){
        const auto& p=input.gear;
        for(double v:{p.module,p.pressure_degrees,p.shift,p.helix_degrees,p.cutter_depth,p.cutter_radius,
                p.tip_shortening,p.thickness_reduction,input.cutter_shift,input.rim_thickness,refinement})
            require(std::isfinite(v),"Internal gear parameters must be finite");
        require(p.module>1e-6&&p.teeth>input.cutter_teeth&&p.teeth<=1000&&input.cutter_teeth>=2&&
            p.pressure_degrees>0&&p.pressure_degrees<90&&
            (p.helix_degrees==0||(p.kind==Kind::InternalHelical&&std::abs(p.helix_degrees)<90))&&p.cutter_depth>0&&
            p.cutter_radius>=0&&p.tip_shortening>=0&&p.thickness_reduction>=0&&input.rim_thickness>0&&
            refinement>0&&refinement<=1,"Invalid internal gear or pinion cutter parameters");
        const double normal_alpha=p.pressure_degrees*pi/180;
        const double cos_beta=std::cos(p.helix_degrees*pi/180);
        alpha=p.helix_degrees==0?normal_alpha:std::atan(std::tan(normal_alpha)/cos_beta);
        ratio=double(p.teeth)/input.cutter_teeth;
        r=p.module*p.teeth/(2*cos_beta);rb=r*std::cos(alpha);
        cutter_r=p.module*input.cutter_teeth/(2*cos_beta);cutter_rb=cutter_r*std::cos(alpha);
        working_alpha=internal_detail::inverse_involute(involute(alpha)+
            2*(p.shift-input.cutter_shift)*std::tan(normal_alpha)/(p.teeth-input.cutter_teeth));
        center_distance=(r-cutter_r)*std::cos(alpha)/std::cos(working_alpha);
        cutter_ra=cutter_r+p.module*(p.cutter_depth+input.cutter_shift);rho=p.module*p.cutter_radius;
        ra=r-p.module*(1-p.shift-p.tip_shortening);rf=center_distance+cutter_ra;
        outer_radius=rf+input.rim_thickness;
        require(ra>rb&&rf>ra&&cutter_ra-rho>cutter_rb,
            "Internal gear tip or rounded cutter does not retain a usable involute");
        cutter_base_angle=pi/(2*input.cutter_teeth)+2*input.cutter_shift*std::tan(normal_alpha)/input.cutter_teeth+
            p.thickness_reduction/(2*cutter_r*cos_beta)+involute(alpha);
        flank_first=(rho+std::sqrt((cutter_ra-rho)*(cutter_ra-rho)-cutter_rb*cutter_rb))/cutter_rb;
        const double u=flank_first;
        const auto cutter_point=rotate({cutter_rb*(std::cos(u)+u*std::sin(u)),
            cutter_rb*(-std::sin(u)+u*std::cos(u))},cutter_base_angle);
        const auto inward_normal=rotate({-std::sin(u),-std::cos(u)},cutter_base_angle);
        corner_center=cutter_point+inward_normal*rho;
        require(corner_center.y>=0&&corner_center.x>0,"Rounded pinion cutter tip intersects its opposite flank");
        root_first=-std::atan2(corner_center.y,corner_center.x)/ratio;
        root_last=(flank_first-working_alpha-cutter_base_angle)/ratio;
        flank_last=(std::sqrt((ra-rb)*(ra+rb))-center_distance*std::sin(working_alpha))/cutter_rb;
        require(flank_last>=0&&flank_last<flank_first&&root_last>root_first,
            "Internal gear intersects the generating pinion below its involute");
        error_budget=std::min(.001,.0005*p.module)*.25*refinement;
        require(norm(point(true,1)-point(false,0))<1e-8*p.module,"Internal generated root does not meet its involute");
        const auto tip=point(false,1);
        require(std::atan2(tip.x,tip.y)<pi/p.teeth,"Internal gear tooth tip is pointed or overlapping");
        fit(true,0,1,root,0);fit(false,0,1,flank,0);
    }

    template<class T> std::pair<detail::Jet<T>,detail::Jet<T>> curve(bool is_root,detail::Jet<T> t)const {
        using J=detail::Jet<T>;
        J x,y;
        if(is_root){
            const J angle=J(root_first)+J(root_last-root_first)*t;
            const auto [s,c]=detail::sincos(angle);
            const auto [sk,ck]=detail::sincos(J(ratio-1)*angle);
            const J cx=J(corner_center.x)*ck-J(corner_center.y)*sk;
            const J cy=J(corner_center.x)*sk+J(corner_center.y)*ck;
            const J vx=-J(center_distance)*s-J(ratio-1)*cy;
            const J vy=-J(center_distance)*c+J(ratio-1)*cx;
            const double length=norm(corner_center),k=ratio-1;
            const auto [sq,cq]=detail::sincos(J(ratio)*angle+J(std::atan2(corner_center.y,corner_center.x)));
            const J speed=internal_detail::sqrt(J(std::pow(center_distance-k*length,2))+
                J(2*center_distance*k*length)*(J(1)-cq));
            x=J(center_distance)*c+cx+J(rho)*vy/speed;
            y=-J(center_distance)*s+cy-J(rho)*vx/speed;
        }else{
            const J u=J(flank_first)+J(flank_last-flank_first)*t;
            const J rotation=-(u-J(working_alpha)-J(cutter_base_angle))/J(ratio)-J(working_alpha);
            const auto [s,c]=detail::sincos(rotation);
            const J px=J(rb),py=J(center_distance*std::sin(working_alpha))+J(cutter_rb)*u;
            x=c*px-s*py;y=s*px+c*py;
        }
        // Same +Y tooth-space convention as the external Profile.
        return {y,x};
    }
    Point point(bool is_root,double t)const {const auto [x,y]=curve(is_root,detail::Jet<double>::variable(t));return {x.c[0],y.c[0]};}
    Point tangent(bool is_root,double t)const {const auto [x,y]=curve(is_root,detail::Jet<double>::variable(t));return {x.c[1],y.c[1]};}
private:
    void fit(bool is_root,double first,double last,std::vector<Cubic>& output,unsigned depth){
        require(depth<30,"Internal gear curve precision could not be reached");
        double bound=std::numeric_limits<double>::infinity();
        try {
            const auto [x,y]=curve(is_root,detail::Jet<detail::Interval>::variable({first,last}));
            bound=detail::up(24*std::hypot(detail::magnitude(x.c[4]),detail::magnitude(y.c[4]))*std::pow(last-first,4)/384);
        }catch(const std::invalid_argument&){}
        if(bound>error_budget){const double mid=(first+last)/2;fit(is_root,first,mid,output,depth+1);fit(is_root,mid,last,output,depth+1);return;}
        require(std::isfinite(bound),"Internal gear derivative bound is not finite");
        const auto a=point(is_root,first),b=point(is_root,last);const double dt=(last-first)/3;
        output.push_back({first,last,bound,{a,a+tangent(is_root,first)*dt,b-tangent(is_root,last)*dt,b}});
        max_bound=std::max(max_bound,bound);
    }
};
}
