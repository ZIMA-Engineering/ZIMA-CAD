#pragma once
#include <zima/kernel/cylindrical_gear_profile.hpp>
#include <zima/kernel/cnc_herringbone_parameters.hpp>
#include <map>
#include <tuple>

// Analytic three-pass radial form milling. Display wires and solid construction
// consume this same tool and motion; tessellation never defines the envelope.
namespace zima::kernel::gearing::cnc_herringbone {
using Vector=std::array<double,3>;
inline Vector subtract(Vector a,Vector b){for(unsigned i=0;i<3;++i)a[i]-=b[i];return a;}
inline Vector scale(Vector a,double s){for(auto& x:a)x*=s;return a;}
inline double length(Vector a){return std::hypot(a[0],a[1],a[2]);}
inline Vector rotate_z(Vector p,double angle){const double c=std::cos(angle),s=std::sin(angle);return {c*p[0]-s*p[1],s*p[0]+c*p[1],p[2]};}
inline void valid(bool value){require(value,"Invalid CNC herringbone tool or path");}
inline void resolved(bool value){require(value,"CNC herringbone cutter envelope could not be resolved");}

class FormTool {
public:
    CylindricalProfile<Parameters> profile;
    struct Meridian {double height,radius,dh,dr;};
    Meridian first,last;
    double root_height{},nose_radius{},nose_center{},join_height{},slope{},flank_begin{};

    explicit FormTool(Parameters p):profile(p),first(inverse(profile.flank_start)),last(inverse(profile.flank_end)),
        root_height(profile.rf),slope(first.dr/first.dh),flank_begin(profile.flank_start){
        // The spherical tip is tangent to the form's straight land. When the
        // original rack-root join lies below that tangency, retain the involute
        // only above a real 0.05-module land. Never reverse the land or invent
        // material below the physical cutter tip.
        const double land=.05*p.module;
        const auto fits=[&](double u){const auto f=inverse(u);const double s=f.dr/f.dh;
            const double c=(f.radius-s*(f.height-root_height))/(std::sqrt(1+s*s)-s);
            return c>0&&s>0&&root_height+c*(1-s/std::sqrt(1+s*s))<=f.height-land;};
        if(!fits(flank_begin)){
            double lo=flank_begin,hi=lo;bool found=false;
            for(unsigned i=1;i<=128;++i){hi=flank_begin+(profile.flank_end-flank_begin)*i/128.;if(fits(hi)){found=true;break;}lo=hi;}
            resolved(found);
            for(unsigned i=0;i<60;++i){const double mid=(lo+hi)*.5;if(fits(mid))hi=mid;else lo=mid;}
            flank_begin=hi;first=inverse(hi);slope=first.dr/first.dh;
        }
        nose_radius=(first.radius-slope*(first.height-root_height))/(std::sqrt(1+slope*slope)-slope);
        nose_center=root_height+nose_radius;
        join_height=nose_center-nose_radius*slope/std::sqrt(1+slope*slope);
        valid(nose_radius>0&&slope>0&&join_height<first.height);
        for(unsigned i=0;i<64;++i){const auto m=inverse(flank_begin+(profile.flank_end-flank_begin)*i/63.);resolved(m.dh>0&&m.dr>0);}
    }

    [[nodiscard]] Meridian inverse(double u)const {
        using J=detail::Jet<double>;auto [x,y]=profile.curve(false,J::variable(u));
        const Point a{x.c[0],y.c[0]},d{x.c[1],y.c[1]},dd{2*x.c[2],2*y.c[2]};
        const double k=std::tan(profile.beta)/profile.r;
        const double nz=k*(a.x*d.x+a.y*d.y),dnz=k*(d.x*d.x+d.y*d.y+a.x*dd.x+a.y*dd.y);
        double t=0;Point point,n;double ft{};
        for(unsigned i=0;i<60;++i){
            point=rotate(a,k*t);n=rotate({d.y,-d.x},k*t);
            const double f=t*n.x-point.x*nz;ft=n.x-k*t*n.y+k*point.y*nz;
            resolved(std::abs(ft)>1e-13);
            if(std::abs(f)<1e-12)break;
            t-=std::clamp(f/ft,-.25*profile.parameters.module,.25*profile.parameters.module);
            resolved(std::isfinite(t)&&std::abs(t)<4*profile.parameters.module);
        }
        point=rotate(a,k*t);n=rotate({d.y,-d.x},k*t);resolved(std::abs(t*n.x-point.x*nz)<1e-9);
        const auto du=rotate(d,k*t),dnu=rotate({dd.y,-dd.x},k*t);
        ft=n.x-k*t*n.y+k*point.y*nz;
        const double dt=-(t*dnu.x-du.x*nz-point.x*dnz)/ft,radius=std::hypot(point.x,t);
        const double dh=du.y+k*point.x*dt,dr=(point.x*(du.x-k*point.y*dt)+t*dt)/radius;
        resolved(radius>0&&std::abs(dh)>1e-10);
        return {point.y,radius,dh,dr};
    }
    [[nodiscard]] double radius_at(double height)const {
        if(height<root_height)return -1;
        if(height<join_height)return std::sqrt(std::max(0.,(height-root_height)*(2*nose_radius-(height-root_height))));
        if(height<first.height)return first.radius+slope*(height-first.height);
        if(height>=last.height)return last.radius+(height-last.height)*last.dr/last.dh;
        double lo=flank_begin,hi=profile.flank_end,u=lo+(hi-lo)*(height-first.height)/(last.height-first.height);
        for(unsigned i=0;i<32;++i){const auto m=inverse(u);const double d=m.height-height;
            if(std::abs(d)<2e-13)return m.radius;if(d<0)lo=u;else hi=u;
            const double n=u-d/m.dh;u=n>lo&&n<hi?n:(lo+hi)*.5;}
        resolved(false);return 0;
    }
};

class Envelope {
public:
    FormTool tool;
    struct Motion {double angle,first,second;};
    struct Meridian {double height,radius,q;};
    struct Result {Vector point;double station,axial_derivative;};
    explicit Envelope(Parameters p):tool(p){
        valid(std::isfinite(p.transition_half_width)&&std::isfinite(p.finishing_half_width)&&std::isfinite(p.finishing_arc)&&
            p.transition_half_width>0&&p.finishing_half_width>p.transition_half_width&&p.finishing_arc>=0);
    }
    [[nodiscard]] Motion motion(double t,int pass)const {
        valid(pass>=-1&&pass<=1);const auto& p=tool.profile.parameters;
        const double k=std::tan(tool.profile.beta)/tool.profile.r,L=p.transition_half_width,x=std::abs(t)/L;
        Motion m;
        if(x<1){m.angle=k*L*(15*x*x-5*std::pow(x,4)+std::pow(x,6))/16;
            m.first=std::copysign(1.,t)*k*(15*x-10*x*x*x+3*std::pow(x,5))/8;
            m.second=k*15*std::pow(1-x*x,2)/(8*L);
        }else m={k*(std::abs(t)-5*L/16),std::copysign(1.,t)*k,0};
        const double f=t/p.finishing_half_width;
        if(std::abs(f)<1){const double a=pass*p.finishing_arc/tool.profile.r;
            m.angle+=a*std::pow(1-f*f,3);
            m.first-=6*a*f*std::pow(1-f*f,2)/p.finishing_half_width;
            m.second+=a*(-6+36*f*f-30*std::pow(f,4))/(p.finishing_half_width*p.finishing_half_width);}
        return m;
    }
    [[nodiscard]] Meridian meridian(unsigned role,double u)const {
        valid(role<4&&u>=0&&u<=1);const auto& c=tool;
        if(role==0){const double angle=u*(pi/2-std::atan(c.slope));
            return {c.root_height+c.nose_radius*(1-std::cos(angle)),c.nose_radius*std::sin(angle),c.nose_center};}
        if(role==1){const double h=c.join_height+(c.first.height-c.join_height)*u;
            const double r=c.first.radius+c.slope*(h-c.first.height);return {h,r,h+r*c.slope};}
        if(role==2){const auto m=c.inverse(c.flank_begin+(c.profile.flank_end-c.flank_begin)*u);
            return {m.height,m.radius,m.height+m.radius*m.dr/m.dh};}
        const double h=c.last.height+std::max(.1*c.profile.parameters.module,c.profile.ra+.1*c.profile.parameters.module-c.last.height)*u;
        const double r=c.last.radius+(h-c.last.height)*c.last.dr/c.last.dh;return {h,r,h+r*c.last.dr/c.last.dh};
    }
    [[nodiscard]] Result at_station(unsigned role,double u,double t,int side,int pass)const {
        valid(side==1||side==-1);const auto m=meridian(role,u);const auto path=motion(t,pass);
        const double a=path.first*m.q,v=std::atan(a);
        return {rotate_z({-side*m.radius*std::cos(v),m.height,t-side*m.radius*std::sin(v)},path.angle),t,
            1-side*m.radius*m.q*path.second/std::pow(1+a*a,1.5)};
    }
    [[nodiscard]] Result at(unsigned role,double u,double z,int side,int pass)const {
        valid(side==1||side==-1);const auto m=meridian(role,u);double lo=z-m.radius,hi=z+m.radius,t=z;
        for(unsigned i=0;i<60;++i){const auto path=motion(t,pass);const double a=path.first*m.q,v=std::atan(a);
            const double residual=t-side*m.radius*std::sin(v)-z;
            const double derivative=1-side*m.radius*m.q*path.second/std::pow(1+a*a,1.5);
            resolved(derivative>.01);
            if(std::abs(residual)<1e-12)return {rotate_z({-side*m.radius*std::cos(v),m.height,z},path.angle),t,derivative};
            if(residual<0)lo=t;else hi=t;const double next=t-residual/derivative;t=next>lo&&next<hi?next:(lo+hi)*.5;
        }
        resolved(false);return {};
    }
    [[nodiscard]] Result at_radius(double radius,double z,int side,int pass)const {
        valid(radius>=tool.root_height);unsigned role=0;
        while(role<3){const auto end=at(role,1,z,side,pass);if(std::hypot(end.point[0],end.point[1])>=radius)break;++role;}
        double lo=0,hi=1,u=.5;
        for(unsigned i=0;i<60;++i){const auto value=at(role,u,z,side,pass);const double r=std::hypot(value.point[0],value.point[1]);
            if(std::abs(r-radius)<2e-12)return value;if(r<radius)lo=u;else hi=u;u=(lo+hi)*.5;}
        resolved(false);return {};
    }
};

// The union's real floor is four trimmed spherical-nose patches. Its two
// ridges belong to neighbouring passes; it is not a filled radial cylinder.
class ThreePassFloor {
public:
    const Envelope& envelope;
    struct Cap {Vector point;double lift,angle;};
    struct Join {double first,second;Vector point;};
    std::map<std::pair<int,double>,Join> cache;
    explicit ThreePassFloor(const Envelope& value):envelope(value){}
    [[nodiscard]] Cap cap(int pass,int side,double gamma,double z)const {
        const auto& c=envelope.tool;const double maximum=pi/2-std::atan(c.slope);
        const auto value=envelope.at(0,gamma/maximum,z,side,pass);const auto path=envelope.motion(value.station,pass);
        const double rho=c.nose_radius*std::sin(gamma),dh=2*c.nose_radius*std::pow(std::sin(gamma/2),2);
        const double x=side*rho/std::sqrt(1+std::pow(path.first*c.nose_center,2));
        return {value.point,std::sqrt(dh*(2*c.root_height+dh)+x*x),path.angle+std::atan2(x,c.root_height+dh)};
    }
    [[nodiscard]] double gamma_at_lift(int pass,int side,double lift,double z)const {
        if(lift==0)return 0;double lo=0,hi=pi/2-std::atan(envelope.tool.slope);
        resolved(cap(pass,side,hi,z).lift>=lift);
        for(unsigned i=0;i<80;++i){const double m=(lo+hi)*.5;const auto value=cap(pass,side,m,z);
            if(std::abs(value.lift-lift)<2e-13*lift)return m;if(value.lift<lift)lo=m;else hi=m;}
        resolved(false);return 0;
    }
    [[nodiscard]] Join join(int lower,double z){
        valid(lower==-1||lower==0);const auto key=std::pair{lower,z};if(auto i=cache.find(key);i!=cache.end())return i->second;
        const auto first=cap(lower,1,0,z),second=cap(lower+1,-1,0,z);
        if(second.angle-first.angle<1e-13){Join result{0,0,first.point};cache.emplace(key,result);return result;}
        const auto evaluate=[&](double gamma){const auto a=cap(lower,1,gamma,z);
            const double gb=gamma_at_lift(lower+1,-1,a.lift,z);const auto b=cap(lower+1,-1,gb,z);
            return std::tuple{a.angle-b.angle,gb,a,b};};
        double lo=0,hi=.2;
        while(std::get<0>(evaluate(hi))<0){hi*=2;resolved(hi<pi/2-std::atan(envelope.tool.slope));}
        for(unsigned i=0;i<65;++i){const double m=(lo+hi)*.5;const auto [gap,gb,a,b]=evaluate(m);
            if(std::abs(gap)<1e-13){resolved(length(subtract(a.point,b.point))<1e-9);
                Join result{m,gb,scale(subtract(a.point,scale(b.point,-1)),.5)};cache.emplace(key,result);return result;}
            if(gap<0)lo=m;else hi=m;}
        resolved(false);return {};
    }
    [[nodiscard]] Vector at(int lower,bool second,double u,double z){
        const auto j=join(lower,z);if(u==1)return j.point;
        return cap(lower+(second?1:0),second?-1:1,u*(second?j.second:j.first),z).point;
    }
};
}
